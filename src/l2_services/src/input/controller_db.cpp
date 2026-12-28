// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/controller_db.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <span>
#include <system_error>
#include <utility>

#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/span_cut.h"
#include "proto/types.h"
#include "svc/card_dirs.h"
#include "svc/input/packed_keys.h"
#include "svc/input/input_device.h"
#include "svc/input/sys_button.h"
#include "svc/text_lines.h"
#include "svc/vfs.h"

namespace mister::svc::input {

namespace {

constexpr std::string_view kLinuxDir = "linux";
constexpr std::string_view kDbDir = "gamecontrollerdb";

struct Rung {
    std::string_view file;
    MapOrigin origin;
};

constexpr std::array<Rung, 2> kRungs{{
    {"gamecontrollerdb_user.txt", MapOrigin::UserDatabase},
    {"gamecontrollerdb.txt", MapOrigin::Database},
}};

enum class Half : std::uint8_t { Low, High };

struct SdlTarget {
    std::string_view name;
    SysButton word;
    Half half;
};

struct SdlName {
    std::string_view name;
    SysButton word;
};

constexpr SdlName kSdlNames[] = {
    {"dpright", kSysBtnRight},
    {"dpleft", kSysBtnLeft},
    {"dpdown", kSysBtnDown},
    {"dpup", kSysBtnUp},
    {"b", kSysBtnA},
    {"a", kSysBtnB},
    {"y", kSysBtnX},
    {"x", kSysBtnY},
    {"leftshoulder", kSysBtnL},
    {"rightshoulder", kSysBtnR},
    {"back", kSysBtnSelect},
    {"start", kSysBtnStart},
    {"guide", kSysBtnCntOk},
    {"guide2", kSysBtnCntEsc},
    {"menufunc", kSysBtnMenuFunc},
    {"leftx", kSysBtnAxis1X},
    {"lefty", kSysBtnAxis1Y},
    {"rightx", kSysBtnAxis2X},
    {"righty", kSysBtnAxis2Y},
    {"asysx", kSysBtnAxisX},
    {"asysy", kSysBtnAxisY},
};

constexpr SdlTarget kMenuHalves[] = {
    {"menuok", kSysBtnMenuFunc, Half::Low},
    {"menuesc", kSysBtnMenuFunc, Half::High},
};

std::optional<SdlTarget> target_of(std::string_view name) noexcept {
    for (const SdlName& n : kSdlNames)
        if (n.name == name)
            return SdlTarget{n.name, n.word, Half::Low};
    for (const SdlTarget& t : kMenuHalves)
        if (infra::ieq(t.name, name))
            return t;
    return std::nullopt;
}

constexpr std::array<EvdevCode, 4>
    kHatX{EvdevCode{ABS_HAT0X}, EvdevCode{ABS_HAT1X}, EvdevCode{ABS_HAT2X}, EvdevCode{ABS_HAT3X}};
constexpr std::array<EvdevCode, 4>
    kHatY{EvdevCode{ABS_HAT0Y}, EvdevCode{ABS_HAT1Y}, EvdevCode{ABS_HAT2Y}, EvdevCode{ABS_HAT3Y}};

struct HatDir {
    std::string_view token;
    bool vertical;
    bool max_edge;
};

constexpr HatDir kHatDirs[] = {
    {"1", true, false},
    {"2", false, true},
    {"4", true, true},
    {"8", false, false},
};

std::optional<EvdevCode> axis_of_edge(EvdevCode edge) noexcept {
    constexpr std::uint16_t kAxes{kAxisCount};
    for (std::uint16_t code = 0; code < kAxes; ++code) {
        const EvdevCode axis{code};
        if (axis.key_emu_min() == edge || axis.key_emu_max() == edge)
            return axis;
    }
    return std::nullopt;
}

std::optional<EvdevCode> source_of(
    std::string_view src,
    const DeviceIndexMaps& numbering
) noexcept {
    enum class Edge : std::uint8_t { Whole, Min, Max };
    Edge edge = Edge::Whole;
    if (src.starts_with('-')) {
        edge = Edge::Min;
        src.remove_prefix(1);
    } else if (src.starts_with('+')) {
        edge = Edge::Max;
        src.remove_prefix(1);
    }
    if (src.empty())
        return std::nullopt;
    const char kind = src.front();
    src.remove_prefix(1);
    switch (kind) {
        case 'b': {
            const std::optional<SdlNumber> n = SdlNumber::parse(src);
            if (!n)
                return std::nullopt;
            return numbering.button(*n);
        }
        case 'a': {
            if (src.ends_with('~'))
                src.remove_suffix(1);
            const std::optional<SdlNumber> n = SdlNumber::parse(src);
            if (!n)
                return std::nullopt;
            const std::optional<EvdevCode> axis = numbering.axis(*n);
            if (!axis)
                return std::nullopt;
            switch (edge) {
                case Edge::Whole:
                    return *axis;
                case Edge::Min:
                    return axis->key_emu_min();
                case Edge::Max:
                    return axis->key_emu_max();
            }
            return std::nullopt;
        }
        case 'h': {
            const std::size_t dot = src.find('.');
            if (dot == std::string_view::npos)
                return std::nullopt;
            const std::optional<SdlNumber> hat = SdlNumber::parse(src.substr(0, dot));
            if (!hat)
                return std::nullopt;
            const std::string_view dir = src.substr(dot + 1);
            for (const HatDir& d : kHatDirs) {
                if (d.token != dir)
                    continue;
                const std::optional<EvdevCode> axis = hat->pick(d.vertical ? kHatY : kHatX);
                if (!axis)
                    return std::nullopt;
                return d.max_edge ? axis->key_emu_max() : axis->key_emu_min();
            }
            return std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

void bind_field(SysWords& w, const SdlTarget& t, EvdevCode code) noexcept {
    PackedKeys& word = w[t.word];
    if (t.half == Half::High) {
        word.hi = word.hi.or_bits(code);
    } else {
        word.lo = word.lo.or_bits(code);
    }
    if (t.word >= kSysBtnAxis1X)
        word = PackedKeys::axis(code);
}

struct DpadStick {
    SysButton stick;
    SysButton dpad;
};

constexpr DpadStick kDpadStickX{kSysBtnAxis1X, kSysBtnRight};
constexpr DpadStick kDpadStickY{kSysBtnAxis1Y, kSysBtnUp};

void stick_from_dpad(SysWords& w, DpadStick pair) noexcept {
    if (w[pair.stick] != PackedKeys{})
        return;
    const EvdevCode edge = w[pair.dpad].lo;
    if (!(edge > kKeyEmuBase))
        return;
    if (const std::optional<EvdevCode> axis = axis_of_edge(edge))
        w[pair.stick] = PackedKeys::axis(*axis);
}

void fix_up(SysWords& w) noexcept {
    PackedKeys& menu = w[kSysBtnMenuFunc];
    if (menu.lo.is_unset())
        menu = PackedKeys::lone(w[kSysBtnA].lo);
    if (menu.hi.is_unset())
        menu.hi = w[kSysBtnB].lo;
    if (w[kSysBtnCntEsc] == PackedKeys{})
        w[kSysBtnCntEsc] = w[kSysBtnCntOk];
    stick_from_dpad(w, kDpadStickX);
    stick_from_dpad(w, kDpadStickY);
    if (w[kSysBtnAxisX] == PackedKeys{})
        w[kSysBtnAxisX] = w[kSysBtnAxis1X];
    if (w[kSysBtnAxisY] == PackedKeys{})
        w[kSysBtnAxisY] = w[kSysBtnAxis1Y];
}

std::optional<SysWords> decode_fields(
    std::string_view fields,
    const DeviceIndexMaps& numbering
) noexcept {
    SysWords w{};
    bool bound = false;
    while (!fields.empty()) {
        const std::size_t comma = fields.find(',');
        const std::string_view field = fields.substr(0, comma);
        fields = comma == std::string_view::npos ? std::string_view{} : fields.substr(comma + 1);
        const std::size_t colon = field.find(':');
        if (colon == std::string_view::npos)
            continue;
        const std::optional<SdlTarget> target = target_of(field.substr(0, colon));
        if (!target)
            continue;
        const std::optional<EvdevCode> code = source_of(field.substr(colon + 1), numbering);
        if (!code)
            continue;
        bind_field(w, *target, *code);
        bound = true;
    }
    if (!bound)
        return std::nullopt;
    fix_up(w);
    return w;
}

constexpr std::string_view kPlatformKey = "platform:";

[[nodiscard]] bool takes_core(std::string_view fields, CoreNames names) noexcept {
    constexpr std::string_view kKey = "mistercore:";
    bool scoped = false;
    while (const std::optional<infra::ByteOffset> at = infra::ifind(fields, kKey)) {
        scoped = true;
        fields = at->tail_of(fields).substr(kKey.size());
        const std::size_t comma = fields.find(',');
        if (comma == std::string_view::npos)
            break;
        const std::string_view entry = fields.substr(0, std::min(comma, fields.find('*')));
        if (infra::istarts_with(names.core, entry) || infra::istarts_with(names.conf, entry))
            return true;
    }
    return !scoped;
}

struct DbLine {
    std::string_view guid;
    std::string_view fields;

    [[nodiscard]] bool for_this_platform(
        std::string_view platform,
        CoreNames names
    ) const noexcept {
        if (infra::istarts_with(platform, "Linux"))
            return true;
        return infra::istarts_with(platform, "MiSTer") && takes_core(fields, names);
    }

    [[nodiscard]] static std::optional<DbLine> of(std::string_view line, CoreNames names) noexcept {
        const std::size_t guid_end = line.find(',');
        if (guid_end == std::string_view::npos)
            return std::nullopt;
        const std::string_view after_guid = line.substr(guid_end + 1);
        const std::size_t name_end = after_guid.find(',');
        if (name_end == std::string_view::npos)
            return std::nullopt;
        const std::string_view rest = after_guid.substr(name_end + 1);
        const std::optional<infra::ByteOffset> platform = infra::ifind(rest, kPlatformKey);
        if (!platform)
            return std::nullopt;
        const DbLine out{line.substr(0, guid_end), platform->head_of(rest)};
        if (!out.for_this_platform(platform->tail_of(rest).substr(kPlatformKey.size()), names))
            return std::nullopt;
        return out;
    }
};

std::string read_text(const Vfs& vfs, std::string_view rel) {
    auto f = vfs.open(rel, OpenMode::ReadWhole);
    if (!f)
        return {};
    auto sz = (*f)->size();
    if (!sz)
        return {};
    std::vector<std::byte> buf = sz->zeroed<std::vector<std::byte>>();
    proto::FileOffset at = proto::kFileStart;
    while (sz->holds(at)) {
        auto n = (*f)->read_at(at, infra::affine::from(std::span<std::byte>(buf), at));
        if (!n || n->empty())
            return {};
        at += proto::FileSize::of(*n);
    }
    return std::string{infra::as_text(std::span<const std::byte>(buf))};
}

std::optional<std::string> last_line_for(
    const Vfs& vfs,
    std::string_view rel,
    const ControllerGuid& guid,
    CoreNames names
) {
    const std::string text = read_text(vfs, rel);
    TextLines cursor{text};
    std::optional<std::string> last{};
    while (const std::optional<std::string_view> line = cursor.next()) {
        const std::optional<DbLine> parsed = DbLine::of(*line, names);
        if (!parsed || !infra::ieq(parsed->guid, guid.view()))
            continue;
        last = std::string{*line};
    }
    return last;
}

void append_field(ControllerGuid& out, std::array<std::uint8_t, 2> le) noexcept {
    constexpr std::string_view kDigits = "0123456789abcdef";
    constexpr unsigned kNibbleBits = 4;
    constexpr std::size_t kNibbleMask = 0x0F;
    constexpr std::string_view kFieldPad = "0000";
    for (const std::uint8_t byte : le) {
        const std::array<char, 2> pair{
            kDigits[std::size_t{byte} >> kNibbleBits],
            kDigits[std::size_t{byte} & kNibbleMask]
        };
        (void)out.append(std::string_view{pair.data(), pair.size()});
    }
    (void)out.append(kFieldPad);
}

}

std::optional<SdlNumber> SdlNumber::parse(std::string_view digits) noexcept {
    if (digits.empty())
        return std::nullopt;
    std::uint16_t value = 0;
    const char* const end = digits.data() + digits.size();
    const auto r = std::from_chars(digits.data(), end, value);
    if (r.ec != std::errc{} || r.ptr != end)
        return std::nullopt;
    return SdlNumber{value};
}

std::optional<EvdevCode> SdlNumber::pick(std::span<const EvdevCode> codes) const noexcept {
    const std::size_t at{v};
    if (at >= codes.size())
        return std::nullopt;
    return codes[at];
}

std::optional<SdlNumber> SdlNumber::of(EvdevCode code, std::span<const EvdevCode> codes) noexcept {
    const auto at = std::ranges::find(codes, code);
    if (at == codes.end())
        return std::nullopt;
    return SdlNumber{static_cast<std::uint16_t>(at - codes.begin())};
}

DeviceIndexMaps DeviceIndexMaps::of(const KeyBits& keys, const AbsBits& abs) {

    const auto codes_in = [](const auto& bits, EvdevRun run) {
        std::vector<EvdevCode> codes;
        for (std::uint16_t bit = 0; bit < bits.size(); ++bit) {
            const EvdevCode code{bit};
            if (run.place_of(code).has_value() && bits.test(bit))
                codes.push_back(code);
        }
        return codes;
    };
    DeviceIndexMaps out;
    out.buttons_ = codes_in(keys, EvdevRun{EvdevCode{BTN_JOYSTICK}, EvdevCode{KEY_MAX - 1}});
    const std::vector<EvdevCode> low = codes_in(
        keys,
        EvdevRun{EvdevCode{}, EvdevCode{BTN_JOYSTICK - 1}}
    );
    out.buttons_.insert(out.buttons_.end(), low.begin(), low.end());
    out.axes_ = codes_in(abs, EvdevRun{EvdevCode{}, EvdevCode{ABS_HAT0X - 1}});
    return out;
}

ControllerGuid ControllerDb::guid_of(const InputDevice& d) noexcept {
    const DeviceIdentity& id = d.identity();

    std::array<std::uint8_t, 2> bustype{};
    std::array<std::uint8_t, 2> version{};
    infra::store_le<std::uint16_t>(std::span{bustype}, id.bustype);
    infra::store_le<std::uint16_t>(std::span{version}, id.version);
    ControllerGuid out{};
    append_field(out, bustype);
    append_field(out, id.vid.bytes_le());
    append_field(out, id.pid.bytes_le());
    append_field(out, version);
    return out;
}

std::optional<SysWords> ControllerDb::decode(
    std::string_view line,
    const DeviceIndexMaps& numbering,
    CoreNames names
) {
    const std::optional<DbLine> parsed = DbLine::of(line, names);
    if (!parsed)
        return std::nullopt;
    return decode_fields(parsed->fields, numbering);
}

auto ControllerDb::first_binding_(
    const Cached& c,
    const DeviceIndexMaps& numbering,
    CoreNames names
) -> std::optional<Match> {
    for (const RungLine& rung : c.lines)
        if (std::optional<SysWords> map = decode(rung.line, numbering, names))
            return Match{*map, rung};
    return std::nullopt;
}

void ControllerDb::keep_for_(CoreNames names) noexcept {
    if (cached_core_.view() == names.core && cached_conf_.view() == names.conf)
        return;
    cache_.fill(std::nullopt);
    (void)cached_core_.assign(names.core);
    (void)cached_conf_.assign(names.conf);
}

auto ControllerDb::match_(const InputDevice& d, CoreNames names) -> std::optional<Match> {

    if (!vfs_ || d.key_bits().none())
        return std::nullopt;
    keep_for_(names);
    const ControllerGuid guid = guid_of(d);
    const DeviceIndexMaps numbering = DeviceIndexMaps::of(d.key_bits(), d.abs_bits());
    for (const std::optional<Cached>& c : cache_)
        if (c && c->guid == guid)
            return first_binding_(*c, numbering, names);
    Cached found{guid, {}};
    for (const Rung& rung : kRungs)
        if (std::optional<std::string>
                line = last_line_for(*vfs_, card_rel({kLinuxDir, kDbDir, rung.file}), guid, names))
            found.lines.push_back(RungLine{rung.origin, std::move(*line)});
    if (!first_binding_(found, numbering, names))
        return std::nullopt;

    (void)std::shift_right(cache_.begin(), cache_.end(), 1);
    std::optional<Cached>& slot = cache_.front();
    slot = std::move(found);
    return first_binding_(*slot, numbering, names);
}

std::optional<DbMap> ControllerDb::lookup(const InputDevice& d, CoreNames names) {
    const std::optional<Match> m = match_(d, names);
    if (!m)
        return std::nullopt;
    return DbMap{m->map, m->from.origin};
}

}
