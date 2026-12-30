// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/gun.h"

#include <linux/input.h>

#include <array>
#include <cstddef>
#include <span>

#include "infra/ascii.h"
#include "infra/endian.h"
#include "svc/input/admission_rule.h"
#include "svc/input/button_map.h"
#include "svc/input/device_identity.h"
#include "svc/input/map_store.h"

namespace mister::svc::input {

namespace {

constexpr std::size_t kCalWords = 4;
constexpr std::size_t kWordBytes = sizeof(std::int32_t);
using CalWords = std::array<AbsValue, kCalWords>;
static_assert(
    kCalWords * kWordBytes == map_spec(MapKind::GunCal).bytes,
    "the four words are the whole file"
);

constexpr CalWords words_of(const GunCal& c) noexcept {
    return {c.y.lo, c.y.hi, c.x.lo, c.x.hi};
}

constexpr GunCal cal_of(const CalWords& w) noexcept {
    const auto [y_lo, y_hi, x_lo, x_hi] = w;
    return GunCal{.x = {x_lo, x_hi}, .y = {y_lo, y_hi}};
}

constexpr GunCal kOrderProbe{.x = {{1}, {2}}, .y = {{3}, {4}}};
static_assert(cal_of(words_of(kOrderProbe)) == kOrderProbe, "the word order round-trips");
static_assert(words_of(kOrderProbe) == CalWords{{{3}, {4}, {1}, {2}}}, "Y's pair is stored first");

constexpr GunCal kCalRasPad{.x = {{2047}, {14337}}, .y = {{0}, {16383}}};
constexpr GunCal kCalWiimote{.x = {{1}, {1023}}, .y = {{0}, {767}}};
constexpr GunCal kCalPositive15{.x = {{0}, {32767}}, .y = {{0}, {32767}}};
constexpr GunCal kCalGunCon2{.x = {{145}, {700}}, .y = {{25}, {245}}};
constexpr GunCal kCalGunCon3{.x = {{-32768}, {32767}}, .y = {{-32768}, {32767}}};
constexpr GunCal kCalSymmetric15{.x = {{-32767}, {32767}}, .y = {{-32767}, {32767}}};
constexpr GunCal kCalRetroShooter{.x = {{0}, {1023}}, .y = {{0}, {767}}};
constexpr GunCal kCalPositive16{.x = {{0}, {65535}}, .y = {{0}, {65535}}};

enum class NameTest : std::uint8_t {
    Any,
    LacksFolded,
    Contains,
    PadNodeOf,
};

struct GunRow {
    Vid vid;
    std::span<const Pid> pids;
    NameTest test;
    std::string_view needle;
    QuirkId family;
    GunCal defaults;
};

constexpr std::array kPidsRasPad{Pid{0x0001}};
constexpr std::array kPidsWiimote{Pid{0x0306}, Pid{0x0330}};
constexpr std::array kPidsRZordAlt{Pid{0x595A}};
constexpr std::array kPidsReflex{Pid{0x127E}};
constexpr std::array kPidsGunCon2{Pid{0x016A}};
constexpr std::array kPidsGunCon3{Pid{0x0800}};
constexpr std::array kPidsGun4Ir{
    Pid{0x8042},
    Pid{0x8043},
    Pid{0x8044},
    Pid{0x8045},
    Pid{0x8046},
    Pid{0x8047},
    Pid{0x8048},
    Pid{0x8049}
};
constexpr std::array kPidsBlamcon{
    Pid{0x0100},
    Pid{0x0101},
    Pid{0x0102},
    Pid{0x0103},
    Pid{0x0200},
    Pid{0x0201},
    Pid{0x0202},
    Pid{0x0203}
};
constexpr std::array kPidsRetroShooter{Pid{0x5750}, Pid{0x5751}, Pid{0x5752}, Pid{0x5753}};
constexpr std::array kPidsSinden{Pid{0x0F01}, Pid{0x0F02}, Pid{0x0F38}, Pid{0x0F39}};
constexpr std::array kPidsXGunner{Pid{0x0001}, Pid{0x0002}, Pid{0x0003}, Pid{0x0004}};

constexpr Vid kVidArduino{0x2341};
constexpr Vid kVidMcsOpen{0x16D0};

constexpr std::array kGunRows{
    GunRow{Vid{0x222A}, kPidsRasPad, NameTest::Any, {}, QuirkId::TouchGun, kCalRasPad},
    GunRow{
        Vid{0x057E},
        kPidsWiimote,
        NameTest::LacksFolded,
        "Pro Controller",
        QuirkId::Wiimote,
        kCalWiimote
    },
    GunRow{kVidArduino, {}, NameTest::Contains, "RZordPsGun", QuirkId::LightGun, kCalPositive15},
    GunRow{
        Vid{0x1209},
        kPidsRZordAlt,
        NameTest::Contains,
        "RZordPsGun",
        QuirkId::LightGun,
        kCalPositive15
    },
    GunRow{
        kVidMcsOpen,
        kPidsReflex,
        NameTest::Contains,
        "ReflexPSGun",
        QuirkId::LightGun,
        kCalPositive15
    },
    GunRow{Vid{0x0B9A}, kPidsGunCon2, NameTest::Any, {}, QuirkId::LightGunCrt, kCalGunCon2},
    GunRow{Vid{0x0B9A}, kPidsGunCon3, NameTest::Any, {}, QuirkId::LightGun, kCalGunCon3},
    GunRow{kVidArduino, kPidsGun4Ir, NameTest::Any, {}, QuirkId::LightGun, kCalPositive15},
    GunRow{Vid{0xF143}, {}, NameTest::PadNodeOf, "OpenFIRE ", QuirkId::OpenFire, kCalSymmetric15},
    GunRow{Vid{0x3673}, kPidsBlamcon, NameTest::Any, {}, QuirkId::LightGun, kCalPositive15},
    GunRow{
        Vid{0x0483},
        kPidsRetroShooter,
        NameTest::Any,
        {},
        QuirkId::LightGunMouse,
        kCalRetroShooter
    },

    GunRow{Vid{0x1209}, kPidsXGunner, NameTest::Any, {}, QuirkId::LightGunMouse, kCalPositive15},
    GunRow{Vid{0x16C0}, kPidsSinden, NameTest::Any, {}, QuirkId::LightGun, kCalPositive16},
    GunRow{kVidMcsOpen, kPidsSinden, NameTest::Any, {}, QuirkId::LightGun, kCalPositive16},
};

constexpr bool holds(std::span<const Pid> pids, Pid pid) noexcept {
    if (pids.empty())
        return true;
    for (const Pid p : pids)
        if (p == pid)
            return true;
    return false;
}

constexpr bool names_match(const GunRow& row, const NodeFacts& node) noexcept {
    const std::string_view name = node.name;
    switch (row.test) {
        case NameTest::Any:
            return true;
        case NameTest::LacksFolded:
            return !infra::icontains(name, row.needle);
        case NameTest::Contains:
            return name.find(row.needle) != std::string_view::npos
                || node.uniq.find(row.needle) != std::string_view::npos;
        case NameTest::PadNodeOf:
            return name.find(row.needle) != std::string_view::npos
                && !name.ends_with("Mouse")
                && !name.ends_with("Keyboard");
    }
    return false;
}

constexpr std::array kTriggerCodes{
    EvdevCode{BTN_LEFT},
    EvdevCode{BTN_TRIGGER},
    EvdevCode{BTN_SOUTH},
    EvdevCode{BTN_EAST}
};

struct GunFamily {
    QuirkId quirk;
    EvdevCode aim_x;
    EvdevCode aim_y;
    std::optional<AbsValue> mirror_x = std::nullopt;

    bool ir_camera = false;

    bool touchscreen = false;
};

constexpr AbsValue kWiimoteIrX{1023};
constexpr AbsValue kWiimoteIrY{767};

constexpr std::array kFamilies{
    GunFamily{QuirkId::LightGun, EvdevCode{ABS_X}, EvdevCode{ABS_Y}},
    GunFamily{QuirkId::OpenFire, EvdevCode{ABS_X}, EvdevCode{ABS_Y}},
    GunFamily{QuirkId::LightGunCrt, EvdevCode{ABS_X}, EvdevCode{ABS_Y}},
    GunFamily{QuirkId::LightGunMouse, EvdevCode{ABS_X}, EvdevCode{ABS_Y}},
    GunFamily{
        .quirk = QuirkId::Wiimote,
        .aim_x = EvdevCode{ABS_HAT0X},
        .aim_y = EvdevCode{ABS_HAT0Y},
        .mirror_x = kWiimoteIrX,
        .ir_camera = true
    },
    GunFamily{
        .quirk = QuirkId::TouchGun,
        .aim_x = EvdevCode{ABS_MT_POSITION_X},
        .aim_y = EvdevCode{ABS_MT_POSITION_Y},
        .touchscreen = true
    },
};

constexpr std::optional<GunFamily> family_of(QuirkId quirk) noexcept {
    for (const GunFamily& f : kFamilies)
        if (f.quirk == quirk)
            return f;
    return std::nullopt;
}

constexpr bool is_ir_axis(const AxisCal& device_cal) noexcept {
    return device_cal.max == kWiimoteIrX || device_cal.max == kWiimoteIrY;
}

constexpr AbsValue read_x(const GunFamily& f, AbsValue value) noexcept {
    return f.mirror_x ? value.mirrored_in(*f.mirror_x) : value;
}

constexpr AbsValue kModeSlot{3};

constexpr AbsValue kNoAimX{0};
constexpr AbsValue kNoAimY{1023};

constexpr std::string_view kGunModeOn = "Light Gun mode is ON";
constexpr std::string_view kGunModeOff = "Light Gun mode is OFF";

}

Ex<GunCal> GunCal::decode(const ButtonMap& map) {
    if (map.kind != MapKind::GunCal || map.blob.size() != map_spec(MapKind::GunCal).bytes) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    CalWords words{};
    std::span<const std::byte> in = map.blob;
    for (AbsValue& w : words) {
        w = AbsValue::load_le(in.first<kWordBytes>());
        in = in.subspan(kWordBytes);
    }
    return cal_of(words);
}

ButtonMap GunCal::encode() const {
    ButtonMap out{.kind = MapKind::GunCal, .blob = {}};
    out.blob.resize(map_spec(MapKind::GunCal).bytes);
    std::span<std::byte> dst = out.blob;
    for (const AbsValue w : words_of(*this)) {
        w.store_le(dst.first<kWordBytes>());
        dst = dst.subspan(kWordBytes);
    }
    return out;
}

std::optional<GunCal> GunCal::defaults_for(QuirkId quirk) noexcept {
    for (const GunRow& row : kGunRows)
        if (row.family == quirk)
            return row.defaults;
    return std::nullopt;
}

std::optional<GunCal> GunCal::defaults_for(QuirkId quirk, VidPidKey device) noexcept {
    for (const GunRow& row : kGunRows) {
        if (row.family == quirk && row.vid == device.vid() && holds(row.pids, device.pid()))
            return row.defaults;
    }
    return defaults_for(quirk);
}

std::optional<QuirkId> classify_gun(const NodeFacts& node) noexcept {
    for (const GunRow& row : kGunRows) {
        if (row.vid == node.vid && holds(row.pids, node.pid) && names_match(row, node))
            return row.family;
    }
    return std::nullopt;
}

std::optional<GunCal> load_gun_cal(
    const MapStore& maps,
    std::string_view core,
    const DeviceIdentity& id
) {
    const Ex<ButtonMap> map = maps.load(core, id, MapKind::GunCal, false);
    if (!map)
        return std::nullopt;
    const Ex<GunCal> cal = GunCal::decode(*map);
    if (!cal || !cal->usable())
        return std::nullopt;
    return *cal;
}

void GunState::bind(QuirkId quirk, std::optional<GunCal> cal) noexcept {
    const std::optional<GunFamily> f = family_of(quirk);
    if (!f || !cal || !cal->usable()) {
        cal_.reset();
        family_ = QuirkId::None;
        aiming_ = false;
        return;
    }

    if (family_ != quirk) {
        aiming_ = !f->touchscreen;
        touching_ = false;
        aim_ = GunPoint{};
    }
    family_ = quirk;
    cal_ = cal;
}

AxisCal GunState::cal_for(EvdevCode code, const AxisCal& device_cal) const noexcept {
    const std::optional<GunFamily> f = family_of(family_);
    if (!cal_ || !f || !aiming_)
        return device_cal;
    if (f->ir_camera && !is_ir_axis(device_cal))
        return device_cal;
    if (code == f->aim_x)
        return cal_->x.over(device_cal);
    if (code == f->aim_y)
        return cal_->y.over(device_cal);
    return device_cal;
}

void GunState::note_raw(EvdevCode code, AbsValue value, const AxisCal& device_cal) noexcept {
    const std::optional<GunFamily> f = family_of(family_);
    if (!f)
        return;
    if (f->touchscreen && touching_ && code == EvdevCode{ABS_MT_SLOT} && value == kModeSlot) {
        touching_ = false;
        toggle_mode();
        return;
    }
    if (!aiming_)
        return;
    if (f->ir_camera && !is_ir_axis(device_cal))
        return;
    if (code == f->aim_x) {
        const AbsValue x = read_x(*f, value);
        if (x != kNoAimX)
            aim_.x = x;
    } else if (code == f->aim_y) {
        if (value != kNoAimY)
            aim_.y = value;
    }
}

std::optional<CameraAxis> GunState::camera_axis(
    EvdevCode code,
    AbsValue value,
    const AxisCal& device_cal
) const noexcept {
    const std::optional<GunFamily> f = family_of(family_);
    if (!f || !f->ir_camera || !is_ir_axis(device_cal))
        return std::nullopt;
    if (code == f->aim_x)
        return CameraAxis{AnalogXy::Axis::X, read_x(*f, value)};
    if (code == f->aim_y)
        return CameraAxis{AnalogXy::Axis::Y, value};
    return CameraAxis{};
}

void GunState::note_key(EvdevCode code, bool pressed) noexcept {
    const std::optional<GunFamily> f = family_of(family_);
    if (!f)
        return;
    if (f->touchscreen)
        touching_ = pressed;
    if (!aiming_)
        return;
    bool trigger = f->touchscreen;
    for (const EvdevCode t : kTriggerCodes)
        if (t == code)
            trigger = true;
    if (trigger)
        aim_.trigger = pressed;
}

void GunState::toggle_mode() noexcept {
    const std::optional<GunFamily> f = family_of(family_);
    if (!f || !f->touchscreen)
        return;
    aiming_ = !aiming_;
    aim_.trigger = false;
    notice_owed_ = true;
}

std::optional<InputNotice> GunState::take_notice() noexcept {
    if (!notice_owed_)
        return std::nullopt;
    notice_owed_ = false;
    return gun_mode_notice(aiming_);
}

InputNotice gun_mode_notice(bool on) noexcept {
    InputNotice n{.kind = InputNoticeKind::GunMode, .text = {}};
    (void)n.text.assign(on ? kGunModeOn : kGunModeOff);
    return n;
}

}
