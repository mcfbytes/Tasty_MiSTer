// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/host_probe.h"

#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/timex.h>
#include <sys/utsname.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/parse_int.h"
#include "infra/prelude.h"
#include "os/card_facts.h"
#include "os/card_name.h"
#include "os/cpu_ticks.h"
#include "os/disk_space.h"
#include "os/host_types.h"
#include "os/kernel_release.h"
#include "os/mem_info.h"
#include "os/mount_row.h"
#include "os/time_facts.h"
#include "os/tz_name.h"
#include "os/process_id.h"
#include "os/small_file.h"

namespace mister::os {
namespace {

using namespace std::string_view_literals;

using ProbePath = FixedStr<256, StrFit::Reject>;

struct Leaf {
    std::string_view v;

    [[nodiscard]] std::optional<ProbePath> under(std::string_view dir) const noexcept {
        ProbePath path{};
        if (!path.assign(dir) || !path.append(v))
            return std::nullopt;
        return path;
    }
};

constexpr Leaf kUptimeLeaf{"/uptime"};
constexpr Leaf kMeminfoLeaf{"/meminfo"};
constexpr Leaf kStatLeaf{"/stat"};
constexpr Leaf kMountinfoLeaf{"/self/mountinfo"};
constexpr Leaf kCpuFreqLeaf{"/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"};
constexpr Leaf kCardSizeLeaf{"/size"};
constexpr Leaf kCardNameLeaf{"/device/name"};
constexpr Leaf kCardMakerLeaf{"/device/manfid"};

constexpr Leaf kWholeFile{};

using AttrBuf = std::array<char, 64>;

constexpr std::string_view kBlanks = " \t\r\n\v\f";
constexpr std::string_view kMemTotalKey = "MemTotal:";
constexpr std::string_view kMemAvailableKey = "MemAvailable:";
constexpr std::string_view kKibUnit = "kB";
constexpr ByteSize kKib = ByteSize::of_bytes(1024);
constexpr std::string_view kCpuPrefix = "cpu";
constexpr std::string_view kMountinfoSeparator = "-";
constexpr std::string_view kReadOnlyOption = "ro";
constexpr char kOptionSeparator = ',';
constexpr char kEscape = '\\';
constexpr ByteSize kSector = ByteSize::of_bytes(512);
constexpr std::string_view kHexPrefix = "0x";
constexpr char kFirstPrintable = ' ';
constexpr char kLastPrintable = '~';
constexpr char kZoneSeparator = '/';
constexpr char kPathSeparator = '/';
constexpr std::string_view kHereDir = ".";
constexpr std::string_view kUpDir = "..";

constexpr std::array kLocalBlockTypes{
    "vfat"sv,
    "msdos"sv,
    "exfat"sv,
    "ext2"sv,
    "ext3"sv,
    "ext4"sv,
    "f2fs"sv,
    "btrfs"sv,
    "xfs"sv,
    "ntfs3"sv,
    "iso9660"sv,
    "udf"sv
};
constexpr std::array kShareTypes{"cifs"sv, "smb3"sv, "nfs"sv, "nfs4"sv, "9p"sv};
constexpr std::array kFuseTypes{"fuse"sv, "fuseblk"sv};
constexpr std::string_view kFuseSubtypePrefix = "fuse.";

[[nodiscard]] constexpr Error malformed(infra::ErrorSite site) noexcept {
    return Error{Errc::bad_format, site, 0};
}

template <std::size_t N>
[[nodiscard]] constexpr bool listed(
    const std::array<std::string_view, N>& table,
    std::string_view word
) noexcept {
    return std::ranges::find(table, word) != table.end();
}

[[nodiscard]] std::string_view next_field(std::string_view& rest) noexcept {
    rest.remove_prefix(std::min(rest.find_first_not_of(kBlanks), rest.size()));
    const std::string_view field = rest.substr(0, rest.find_first_of(kBlanks));
    rest.remove_prefix(field.size());
    return field;
}

[[nodiscard]] std::string_view whole_lines(
    std::string_view text,
    std::span<const char> buf
) noexcept {
    if (text.size() < buf.size())
        return text;
    const std::size_t last_nl = text.rfind('\n');
    return last_nl == std::string_view::npos ? std::string_view{} : text.substr(0, last_nl + 1);
}

[[nodiscard]] Ex<std::string_view> read_text(
    std::string_view dir,
    Leaf leaf,
    std::span<char> buf
) noexcept {
    const std::optional<ProbePath> path = leaf.under(dir);
    if (!path)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    const Ex<std::span<char>> got = read_small_file(path->c_str(), buf);
    if (!got)
        return std::unexpected(got.error());
    return whole_lines(infra::as_text(*got), buf);
}

[[nodiscard]] Ex<std::string_view> read_attr(
    std::string_view dir,
    Leaf leaf,
    std::span<char> buf
) noexcept {
    const Ex<std::string_view> got = read_text(dir, leaf, buf);
    if (!got)
        return std::unexpected(got.error());
    return infra::trim_line_end(*got);
}

[[nodiscard]] bool path_exists(std::string_view path_text) noexcept {
    const std::optional<ProbePath> path = kWholeFile.under(path_text);
    struct stat st{};
    return path && ::stat(path->c_str(), &st) == 0;
}

[[nodiscard]] bool non_empty_file(std::string_view path_text) noexcept {
    const std::optional<ProbePath> path = kWholeFile.under(path_text);
    struct stat st{};
    return path && ::stat(path->c_str(), &st) == 0 && st.st_size > 0;
}

[[nodiscard]] bool service_alive(std::string_view pid_file) noexcept {
    AttrBuf buf{};
    const Ex<std::string_view> text = read_attr(pid_file, kWholeFile, buf);
    if (!text)
        return false;
    const std::optional<int> raw = infra::parse_int<int>(*text);
    const std::optional<ProcessId> pid = raw ? ProcessId::of(*raw) : std::nullopt;
    return pid && pid->presence() != ProcessId::Presence::Gone;
}

[[nodiscard]] bool clock_synchronised() noexcept {
    timex tx{};
    return ::adjtimex(&tx) != -1 && (tx.status & STA_UNSYNC) == 0;
}

class TickFields {
public:
    explicit TickFields(std::string_view fields) noexcept : rest_(fields) {}

    [[nodiscard]] CpuTickCount required() noexcept { return next_(Need::Required); }

    [[nodiscard]] CpuTickCount trailing() noexcept { return next_(Need::Trailing); }

    [[nodiscard]] bool failed() const noexcept { return failed_; }

private:
    enum class Need : std::uint8_t { Required, Trailing };

    [[nodiscard]] CpuTickCount next_(Need need) noexcept {
        const std::string_view field = next_field(rest_);
        if (field.empty()) {
            failed_ = failed_ || need == Need::Required;
            return CpuTickCount{};
        }
        const std::optional<std::uint64_t> ticks = infra::parse_int<std::uint64_t>(field);
        if (!ticks)
            failed_ = true;
        return CpuTickCount{ticks.value_or(0)};
    }

    std::string_view rest_;
    bool failed_ = false;
};

[[nodiscard]] bool is_per_cpu(std::string_view name) noexcept {
    return name.starts_with(kCpuPrefix)
        && infra::parse_int<unsigned>(name.substr(kCpuPrefix.size())).has_value();
}

[[nodiscard]] std::optional<CpuTicks> cpu_ticks_of(std::string_view fields) noexcept {
    TickFields t{fields};
    const CpuTickCount user = t.required();
    const CpuTickCount nice = t.required();
    const CpuTickCount system = t.required();
    const CpuTickCount idle = t.required();
    const CpuTickCount iowait = t.trailing();
    const CpuTickCount irq = t.trailing();
    const CpuTickCount softirq = t.trailing();
    const CpuTickCount steal = t.trailing();
    if (t.failed())
        return std::nullopt;
    const CpuTickCount busy = user + nice + system + irq + softirq + steal;
    return CpuTicks{.busy = busy, .total = busy + idle + iowait};
}

[[nodiscard]] std::optional<char> take_octal_escape(std::string_view& rest) noexcept {
    constexpr std::size_t kEscapeBytes = 4;
    if (rest.size() < kEscapeBytes || rest.front() != kEscape)
        return std::nullopt;
    const std::string_view digits = rest.substr(1, kEscapeBytes - 1);
    if (digits.front() < '0' || digits.front() > '7')
        return std::nullopt;
    const std::optional<char> c = infra::parse_int<char>(digits, infra::Radix::Octal);
    if (c)
        rest.remove_prefix(kEscapeBytes);
    return c;
}

template <std::size_t N>
void assign_unescaped(FixedStr<N, StrFit::Clip>& out, std::string_view text) noexcept {
    out.clear();
    while (!text.empty()) {
        const std::size_t at = text.find(kEscape);
        (void)out.append(text.substr(0, at));
        if (at == std::string_view::npos)
            return;
        text.remove_prefix(at);
        if (const std::optional<char> c = take_octal_escape(text)) {
            (void)out.append(std::string_view{&*c, 1});
        } else {
            (void)out.append(text.substr(0, 1));
            text.remove_prefix(1);
        }
    }
}

[[nodiscard]] bool mounted_read_only(std::string_view options) noexcept {
    while (!options.empty()) {
        const std::size_t comma = options.find(kOptionSeparator);
        if (options.substr(0, comma) == kReadOnlyOption)
            return true;
        options.remove_prefix(comma == std::string_view::npos ? options.size() : comma + 1);
    }
    return false;
}

[[nodiscard]] std::optional<MountRow> mount_row_of(std::string_view line) noexcept {
    std::string_view f = line;
    (void)next_field(f);
    (void)next_field(f);
    (void)next_field(f);
    (void)next_field(f);
    const std::string_view mount_point = next_field(f);
    const std::string_view options = next_field(f);
    if (options.empty())
        return std::nullopt;
    std::string_view tag = next_field(f);
    while (!tag.empty() && tag != kMountinfoSeparator)
        tag = next_field(f);
    const std::string_view fs_type = next_field(f);
    const std::string_view source = next_field(f);
    if (fs_type.empty() || source.empty())
        return std::nullopt;
    MountRow row{};
    assign_unescaped(row.device, source);
    assign_unescaped(row.mount_point, mount_point);
    (void)row.fs_type.assign(fs_type);
    row.kind = mount_kind_of(fs_type);
    row.read_only = mounted_read_only(options);
    return row;
}

[[nodiscard]] constexpr bool zone_char(char c) noexcept {
    return infra::ascii_alnum(c) || c == '_' || c == '+' || c == '-';
}

[[nodiscard]] constexpr bool printable(char c) noexcept {
    return c >= kFirstPrintable && c <= kLastPrintable;
}

}

bool MountRow::holds(std::string_view path) const noexcept {
    const std::string_view point = mount_point.view();
    if (point.empty() || !path.starts_with(point))
        return false;
    return path.size() == point.size()
        || point.back() == kPathSeparator
        || path[point.size()] == kPathSeparator;
}

MountKind mount_kind_of(std::string_view fs_type) noexcept {
    if (listed(kLocalBlockTypes, fs_type))
        return MountKind::LocalBlock;
    if (listed(kShareTypes, fs_type))
        return MountKind::NetworkShare;
    if (listed(kFuseTypes, fs_type) || fs_type.starts_with(kFuseSubtypePrefix))
        return MountKind::Fuse;
    return MountKind::Virtual;
}

Ex<CardName> CardName::parse(std::string_view text) noexcept {
    if (text.empty() || text.size() > kMaxBytes || !std::ranges::all_of(text, [](char c) {
            return printable(c);
        }))
        return std::unexpected(malformed(ERR_SITE()));
    CardName out{};
    if (!out.text_.assign(text))
        return std::unexpected(malformed(ERR_SITE()));
    return out;
}

Ex<CardMaker> CardMaker::parse(std::string_view text) noexcept {
    const std::string_view digits = infra::istarts_with(text, kHexPrefix)
        ? text.substr(kHexPrefix.size())
        : text;
    const std::optional<std::uint8_t> mid = infra::parse_int<std::uint8_t>(
        digits,
        infra::Radix::Hex
    );
    if (!mid)
        return std::unexpected(malformed(ERR_SITE()));
    return CardMaker{*mid};
}

Ex<TzName> TzName::parse(std::string_view text) noexcept {
    if (text.empty() || text.size() > kMaxBytes || text.front() == kZoneSeparator)
        return std::unexpected(malformed(ERR_SITE()));
    std::string_view rest = text;
    for (;;) {
        const std::size_t slash = rest.find(kZoneSeparator);
        const std::string_view part = rest.substr(0, slash);
        if (part.empty()
            || part == kHereDir
            || part == kUpDir
            || !std::ranges::all_of(part, [](char c) { return zone_char(c); }))
            return std::unexpected(malformed(ERR_SITE()));
        if (slash == std::string_view::npos)
            break;
        rest.remove_prefix(slash + 1);
    }
    TzName out{};
    if (!out.text_.assign(text))
        return std::unexpected(malformed(ERR_SITE()));
    return out;
}

[[nodiscard]] Ex<Uptime> parse_uptime(std::string_view proc_uptime) noexcept {
    std::string_view rest = proc_uptime;
    const std::string_view first = next_field(rest);
    const std::optional<std::uint32_t> secs = infra::parse_int<std::uint32_t>(
        first.substr(0, first.find('.'))
    );
    if (!secs)
        return std::unexpected(malformed(ERR_SITE()));
    return Uptime::of(std::chrono::seconds{*secs});
}

[[nodiscard]] Ex<MemInfo> parse_meminfo(std::string_view proc_meminfo) noexcept {
    std::optional<ByteSize> total;
    std::optional<ByteSize> available;
    std::string_view rest = proc_meminfo;
    while (!rest.empty()) {
        std::string_view f = infra::next_line(rest);
        const std::string_view key = next_field(f);
        if (key != kMemTotalKey && key != kMemAvailableKey)
            continue;
        const std::optional<std::uint64_t> kib = infra::parse_int<std::uint64_t>(next_field(f));
        if (!kib || next_field(f) != kKibUnit)
            return std::unexpected(malformed(ERR_SITE()));
        (key == kMemTotalKey ? total : available) = kKib.times(*kib);
    }
    if (!total || !available)
        return std::unexpected(malformed(ERR_SITE()));
    return MemInfo{.total = *total, .available = *available};
}

[[nodiscard]] Ex<std::span<CpuTicks>> parse_cpu_ticks(
    std::string_view proc_stat,
    std::span<CpuTicks> out
) noexcept {
    std::size_t filled = 0;
    bool any = false;
    std::string_view rest = proc_stat;
    while (!rest.empty()) {
        std::string_view f = infra::next_line(rest);
        if (!is_per_cpu(next_field(f)))
            continue;
        any = true;
        const std::optional<CpuTicks> ticks = cpu_ticks_of(f);
        if (!ticks)
            return std::unexpected(malformed(ERR_SITE()));
        if (filled < out.size())
            out[filled++] = *ticks;
    }
    if (!any)
        return std::unexpected(malformed(ERR_SITE()));
    return out.first(filled);
}

[[nodiscard]] Ex<std::span<MountRow>> parse_mountinfo(
    std::string_view mountinfo,
    std::span<MountRow> out
) noexcept {
    std::size_t filled = 0;
    std::string_view rest = mountinfo;
    while (!rest.empty() && filled < out.size()) {
        const std::optional<MountRow> row = mount_row_of(infra::next_line(rest));
        if (row && row->kind != MountKind::Virtual)
            out[filled++] = *row;
    }
    return out.first(filled);
}

[[nodiscard]] Ex<Uptime> read_uptime(const HostProbePaths& paths) noexcept {
    AttrBuf buf{};
    const Ex<std::string_view> text = read_text(paths.proc, kUptimeLeaf, buf);
    if (!text)
        return std::unexpected(text.error());
    return parse_uptime(*text);
}

[[nodiscard]] Ex<MemInfo> read_meminfo(const HostProbePaths& paths) noexcept {
    constexpr std::size_t kMeminfoBytes = 2048;
    std::array<char, kMeminfoBytes> buf{};
    const Ex<std::string_view> text = read_text(paths.proc, kMeminfoLeaf, buf);
    if (!text)
        return std::unexpected(text.error());
    return parse_meminfo(*text);
}

[[nodiscard]] Ex<std::span<CpuTicks>> read_cpu_ticks(
    const HostProbePaths& paths,
    std::span<CpuTicks> out
) noexcept {
    constexpr std::size_t kStatBytes = 4096;
    std::array<char, kStatBytes> buf{};
    const Ex<std::string_view> text = read_text(paths.proc, kStatLeaf, buf);
    if (!text)
        return std::unexpected(text.error());
    return parse_cpu_ticks(*text, out);
}

std::optional<CpuKhz> read_cpu_khz(const HostProbePaths& paths) noexcept {
    AttrBuf buf{};
    const Ex<std::string_view> text = read_attr(paths.sys, kCpuFreqLeaf, buf);
    if (!text)
        return std::nullopt;
    const std::optional<std::uint32_t> khz = infra::parse_int<std::uint32_t>(*text);
    if (!khz)
        return std::nullopt;
    return CpuKhz::of(*khz);
}

[[nodiscard]] Ex<std::span<MountRow>> read_mounts(
    const HostProbePaths& paths,
    std::span<MountRow> out
) noexcept {
    constexpr std::size_t kMountinfoBytes = 16384;
    std::array<char, kMountinfoBytes> buf{};
    const Ex<std::string_view> text = read_text(paths.proc, kMountinfoLeaf, buf);
    if (!text)
        return std::unexpected(text.error());
    return parse_mountinfo(*text, out);
}

[[nodiscard]] Ex<DiskSpace> local_space(std::string_view mount_point) noexcept {
    const std::optional<ProbePath> path = kWholeFile.under(mount_point);
    if (!path)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    struct statvfs st{};
    int rc = ::statvfs(path->c_str(), &st);
    while (rc != 0 && errno == EINTR)
        rc = ::statvfs(path->c_str(), &st);
    if (rc != 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    const ByteSize block = ByteSize::of_bytes(st.f_frsize);
    return DiskSpace{.total = block.times(st.f_blocks), .free = block.times(st.f_bavail)};
}

std::optional<CardFacts> read_card(const HostProbePaths& paths) noexcept {
    AttrBuf buf{};
    const Ex<std::string_view> size_text = read_attr(paths.card_device, kCardSizeLeaf, buf);
    if (!size_text)
        return std::nullopt;
    const std::optional<std::uint64_t> sectors = infra::parse_int<std::uint64_t>(*size_text);
    if (!sectors)
        return std::nullopt;

    const Ex<std::string_view> name_text = read_attr(paths.card_device, kCardNameLeaf, buf);
    if (!name_text)
        return std::nullopt;
    const Ex<CardName> name = CardName::parse(*name_text);
    if (!name)
        return std::nullopt;
    const Ex<std::string_view> maker_text = read_attr(paths.card_device, kCardMakerLeaf, buf);
    if (!maker_text)
        return std::nullopt;
    const Ex<CardMaker> maker = CardMaker::parse(*maker_text);
    if (!maker)
        return std::nullopt;
    return CardFacts{.size = kSector.times(*sectors), .name = *name, .maker = *maker};
}

TimeFacts read_time_facts(const HostProbePaths& paths) noexcept {
    TimeFacts facts{};
    facts.clock_chip = path_exists(paths.rtc);
    if (clock_synchronised()) {
        facts.source = TimeSource::Network;
    } else if (facts.clock_chip) {
        facts.source = TimeSource::ClockChip;
    }
    facts.zone_set = non_empty_file(paths.zone_file);
    facts.time_service = service_alive(paths.ntp_pid_file);
    return facts;
}

KernelRelease read_kernel_release() noexcept {
    KernelRelease release{};
    utsname u{};
    if (::uname(&u) == 0)
        (void)release.assign(std::string_view{u.release});
    return release;
}

}
