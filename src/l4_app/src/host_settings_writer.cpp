// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/host_settings_writer.h"

#include <array>
#include <bit>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "infra/errno.h"
#include "infra/file_mode.h"
#include "infra/message_sum.h"
#include "infra/rename_files.h"
#include "os/file_create.h"
#include "os/local_time.h"
#include "os/replace_file.h"
#include "os/write_all.h"
#include "svc/vfs.h"

namespace mister::app {
namespace {

constexpr infra::ByteCount kTextMax{64 * 1024};
constexpr std::string_view kTmpSuffix = ".tmp";

constexpr std::string_view kAsidePrefix = "_";

constexpr std::string_view kBlank = " \t\v\f\r";
constexpr std::string_view kValueEnd = " \t\v\f\r#";

constexpr std::string_view
    kStampText = "Time zone detection was turned off in the MiSTer menu.\n"
                 "Delete this file, or turn Detect time zone on, to detect again.\n";

struct StorageWord {
    int v = 0;

    [[nodiscard]] static constexpr std::optional<StorageWord> of(StorageDevice device) noexcept {
        switch (device) {
            case StorageDevice::SdCard:
                return StorageWord{0};
            case StorageDevice::Usb:
                return StorageWord{1};
        }
        return std::nullopt;
    }

    [[nodiscard]] constexpr StorageDevice device() const noexcept {
        return v == 0 ? StorageDevice::SdCard : StorageDevice::Usb;
    }
};

using StorageBytes = std::array<std::byte, sizeof(StorageWord)>;

struct Spelling {
    SwitchValue value;
    std::string_view text;
};

constexpr std::array kYesNo{Spelling{SwitchValue::On, "yes"}, Spelling{SwitchValue::Off, "no"}};
constexpr std::array kPolicy{
    Spelling{SwitchValue::Stock, "stock"},
    Spelling{SwitchValue::Limited, "limited"},
    Spelling{SwitchValue::LanOnly, "lan"},
    Spelling{SwitchValue::Off, "off"}
};

[[nodiscard]] std::span<const Spelling> spellings_of(const ServiceSwitchInfo& info) noexcept {
    if (info.allowed.contains(SwitchValue::On))
        return std::span<const Spelling>{kYesNo};
    return std::span<const Spelling>{kPolicy};
}

[[nodiscard]] std::optional<std::string_view> spelled(
    const ServiceSwitchInfo& info,
    SwitchValue value
) noexcept {
    for (const Spelling& s : spellings_of(info))
        if (s.value == value)
            return s.text;
    return std::nullopt;
}

[[nodiscard]] std::string_view after_blanks(std::string_view s) noexcept {
    const std::size_t at = s.find_first_not_of(kBlank);
    return at == std::string_view::npos ? std::string_view{} : s.substr(at);
}

struct ConfKey {
    std::string_view name;

    [[nodiscard]] std::optional<std::string_view> value_on(std::string_view line) const noexcept {
        std::string_view rest = after_blanks(line);
        if (!rest.starts_with(name))
            return std::nullopt;
        rest = after_blanks(rest.substr(name.size()));
        if (!rest.starts_with('='))
            return std::nullopt;
        rest = after_blanks(rest.substr(1));
        const std::size_t end = rest.find_first_of(kValueEnd);
        const std::string_view value = rest.substr(0, end);
        const std::string_view tail = end == std::string_view::npos
            ? std::string_view{}
            : after_blanks(rest.substr(end));
        if (!tail.empty() && !tail.starts_with('#'))
            return std::nullopt;
        return value;
    }

    [[nodiscard]] std::optional<std::string_view> last_in(std::string_view text) const noexcept {
        std::optional<std::string_view> last;
        std::string_view rest = text;
        while (!rest.empty()) {
            const std::size_t nl = rest.find('\n');
            const std::string_view line = rest.substr(0, nl);
            if (value_on(line))
                last = line;
            if (nl == std::string_view::npos)
                break;
            rest.remove_prefix(nl + 1);
        }
        return last;
    }
};

[[nodiscard]] SwitchValue conf_value(std::string_view text, const ServiceSwitchInfo& info) {
    const ConfKey key{info.name};
    const std::optional<std::string_view> at = key.last_in(text);
    if (!at)
        return info.stock;
    const std::string_view value = key.value_on(*at).value_or("");
    for (const Spelling& s : spellings_of(info))
        if (info.allowed.contains(s.value) && infra::ieq(value, s.text))
            return s.value;
    return info.stock;
}

[[nodiscard]] std::string with_setting(std::string_view text, ConfKey key, std::string_view value) {
    std::string line{key.name};
    line += '=';
    line += value;
    if (const std::optional<std::string_view> at = key.last_in(text)) {
        std::string_view old = *at;
        const bool cr = old.ends_with('\r');
        if (cr)
            old.remove_suffix(1);

        if (const std::size_t hash = old.find('#'); hash != std::string_view::npos) {
            line += ' ';
            line += old.substr(hash);
        }
        if (cr)
            line += '\r';
        std::string out{std::string_view{text.begin(), at->begin()}};
        out += line;
        out += std::string_view{at->end(), text.end()};
        return out;
    }
    const std::string_view eol = text.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
    std::string out{text};
    if (!out.empty() && !out.ends_with('\n'))
        out += eol;
    out += line;
    out += eol;
    return out;
}

struct Dir {
    std::string_view path;

    [[nodiscard]] std::string file(std::string_view name) const {
        std::string out{path};
        out += '/';
        out += name;
        return out;
    }
};

[[nodiscard]] bool exists(const std::string& path) noexcept {
    return os::path_kind(path.c_str()) != os::PathKind::Absent;
}

[[nodiscard]] bool is_file(const std::string& path) noexcept {
    return os::path_kind(path.c_str()) == os::PathKind::Regular;
}

[[nodiscard]] std::optional<std::string> read_whole(const std::string& path) {
    const auto fd = os::open_existing(path.c_str(), os::OpenFlags::read_only());
    if (!fd) {
        if (fd.error() == infra::Errno{ENOENT})
            return std::string{};
        return std::nullopt;
    }
    std::string buf;
    (kTextMax + infra::ByteCount{1}).resize_in(buf);
    const auto got = os::read_all(*fd, std::as_writable_bytes(std::span(buf)));
    if (!got || infra::ByteCount{got->size()} > kTextMax)
        return std::nullopt;
    buf.resize(got->size());
    return buf;
}

[[nodiscard]] HostEditVerdict replaced(const std::string& dest, std::span<const std::byte> bytes) {
    std::string tmp{dest};
    tmp += kTmpSuffix;
    const auto done = os::replace_file(
        infra::RenameFiles{.tmp = tmp, .dest = dest},
        bytes,
        infra::kSharedFileMode,
        os::ReplaceSync::File
    );
    return done ? HostEditVerdict::Written : HostEditVerdict::WriteFailed;
}

[[nodiscard]] HostEditVerdict replaced(const std::string& dest, std::string_view text) {
    return replaced(dest, std::as_bytes(std::span<const char>{text.data(), text.size()}));
}

struct HostFiles {
    bool security_reader = false;
    bool samba_conf = false;

    std::optional<std::string> conf{};
};

[[nodiscard]] HostFiles host_files(const HostSettingsPaths& paths) {
    HostFiles out{
        .security_reader = exists(std::string{paths.security_sh}),
        .samba_conf = exists(std::string{paths.samba_conf})
    };
    if (out.security_reader)
        out.conf = read_whole(std::string{paths.security_conf});
    return out;
}

[[nodiscard]] bool carried(const ServiceSwitchInfo& info, const HostFiles& files) noexcept {
    switch (info.needs) {
        case SwitchNeeds::Nothing:
            return true;
        case SwitchNeeds::SecurityReader:
            return files.security_reader;
        case SwitchNeeds::SambaConfig:
            return files.samba_conf;
    }
    return false;
}

[[nodiscard]] SwitchState state_in(
    const ServiceSwitchInfo& info,
    const HostFiles& files,
    const HostSettingsPaths& paths
) {
    if (!carried(info, files))
        return SwitchState{};
    switch (info.store) {
        case SwitchStore::SecurityConf:
            return SwitchState{.value = conf_value(files.conf.value_or(std::string{}), info)};
        case SwitchStore::PresentMeansOn:
        case SwitchStore::PresentMeansOff: {
            const bool present = exists(Dir{paths.linux_dir}.file(info.name));
            const bool on = present == (info.store == SwitchStore::PresentMeansOn);
            return SwitchState{.value = on ? SwitchValue::On : SwitchValue::Off};
        }
    }
    return SwitchState{};
}

struct PresenceFile {
    std::string file;
    std::string aside;

    [[nodiscard]] static PresenceFile of(
        const ServiceSwitchInfo& info,
        const HostSettingsPaths& paths
    ) {
        const Dir dir{paths.linux_dir};
        std::string aside_name{kAsidePrefix};
        aside_name += info.name;
        return PresenceFile{.file = dir.file(info.name), .aside = dir.file(aside_name)};
    }

    [[nodiscard]] HostEditVerdict restore() const noexcept {
        return os::rename_over(infra::RenameFiles{aside, file}) ? HostEditVerdict::Written
                                                                : HostEditVerdict::WriteFailed;
    }

    [[nodiscard]] HostEditVerdict set_aside() const noexcept {
        return os::rename_over(infra::RenameFiles{file, aside}) ? HostEditVerdict::Written
                                                                : HostEditVerdict::WriteFailed;
    }
};

[[nodiscard]] HostEditVerdict placed(
    const ServiceSwitchInfo& info,
    SwitchValue value,
    const HostSettingsPaths& paths
) {
    const bool means_on = info.store == SwitchStore::PresentMeansOn;
    const bool want_present = means_on == (value == SwitchValue::On);
    const PresenceFile presence = PresenceFile::of(info, paths);
    if (want_present) {
        if (means_on && exists(presence.aside))
            return presence.restore();
        return replaced(presence.file, means_on ? std::string_view{} : kStampText);
    }
    if (means_on)
        return presence.set_aside();
    return os::remove_file(presence.file.c_str()) ? HostEditVerdict::Written
                                                  : HostEditVerdict::WriteFailed;
}

}

ServicesView HostSettingsWriter::read() const noexcept {
    ServicesView out{};
    const HostFiles files = host_files(paths_);
    for (const ServiceSwitchInfo& info : kServiceSwitches)
        out.switches[infra::ordinal(info.which)] = state_in(info, files, paths_);
    out.next_storage = next_storage();
    return out;
}

HostEditVerdict HostSettingsWriter::set(ServiceSwitch which, SwitchValue value) noexcept {
    if (infra::ordinal(which) >= kServiceSwitches.size())
        return HostEditVerdict::RefusedValue;
    if (infra::ordinal(value) >= infra::ordinal(SwitchValue::kCount))
        return HostEditVerdict::RefusedValue;
    const ServiceSwitchInfo& info = switch_info(which);
    if (!info.writable || !info.allowed.contains(value))
        return HostEditVerdict::RefusedValue;

    const HostFiles files = host_files(paths_);
    const SwitchState now = state_in(info, files, paths_);
    if (!now.value)
        return HostEditVerdict::RefusedAbsent;
    if (*now.value == value)
        return HostEditVerdict::Unchanged;

    switch (info.store) {
        case SwitchStore::SecurityConf: {
            const std::optional<std::string_view> text = spelled(info, value);
            if (!files.conf || !text)
                return HostEditVerdict::WriteFailed;
            return replaced(
                std::string{paths_.security_conf},
                with_setting(*files.conf, ConfKey{info.name}, *text)
            );
        }
        case SwitchStore::PresentMeansOn:
        case SwitchStore::PresentMeansOff:
            return placed(info, value, paths_);
    }
    return HostEditVerdict::WriteFailed;
}

HostEditVerdict HostSettingsWriter::set_zone(os::TzName zone) noexcept {
    if (zone.view().empty())
        return HostEditVerdict::RefusedAbsent;
    const std::string source = Dir{paths_.zoneinfo}.file(zone.view());
    if (!is_file(source))
        return HostEditVerdict::RefusedAbsent;
    const std::optional<std::string> bytes = read_whole(source);
    if (!bytes || bytes->empty())
        return HostEditVerdict::WriteFailed;

    const std::string dest{paths_.zone_file};
    if (const std::optional<std::string> held = read_whole(dest); held && *held == *bytes)
        return HostEditVerdict::Unchanged;
    const HostEditVerdict verdict = replaced(dest, std::string_view{*bytes});

    if (verdict == HostEditVerdict::Written)
        os::reload_zone();
    return verdict;
}

HostEditVerdict HostSettingsWriter::set_storage(StorageDevice device) noexcept {
    const std::optional<StorageWord> word = StorageWord::of(device);
    if (!word)
        return HostEditVerdict::RefusedValue;

    if (device == StorageDevice::Usb && !svc::first_usb_drive(paths_.media_dir))
        return HostEditVerdict::RefusedAbsent;
    if (next_storage() == device)
        return HostEditVerdict::Unchanged;
    const StorageBytes bytes = std::bit_cast<StorageBytes>(*word);
    return replaced(std::string{paths_.storage_file}, std::span<const std::byte>{bytes});
}

StorageDevice HostSettingsWriter::next_storage() const noexcept {
    const std::optional<std::string> text = read_whole(std::string{paths_.storage_file});
    std::array<char, sizeof(StorageWord)> raw{};
    if (!text || text->size() < raw.size())
        return StorageDevice::SdCard;
    text->copy(raw.data(), raw.size());
    return std::bit_cast<StorageWord>(raw).device();
}

}
