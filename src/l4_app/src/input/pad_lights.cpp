// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/pad_lights.h"

#include <algorithm>
#include <cstddef>
#include <span>

#include "infra/fixed_str.h"
#include "os/dir_walk.h"
#include "svc/input/fnv1a_32.h"
#include "svc/input/led_path.h"
#include "svc/input/vid_pid_key.h"

namespace mister::app::input {

namespace {

using svc::input::LedLevel;
using svc::input::LedPath;
using svc::input::VidPidKey;

class PadNumber {
public:
    static constexpr std::uint8_t kNone = 0;
    static constexpr std::uint8_t kLast = 7;
    static constexpr std::uint8_t kLastPlayerId = 5;

    [[nodiscard]] static constexpr PadNumber of(std::optional<svc::PlayerIndex> p) noexcept {
        return PadNumber{p ? static_cast<std::uint8_t>(std::min(p->v + 1, int{kLast})) : kNone};
    }

    [[nodiscard]] constexpr bool none() const noexcept { return n_ == kNone; }

    [[nodiscard]] constexpr LedLevel lamp(std::size_t i) const noexcept {
        constexpr std::array<std::uint8_t, kLast + 1>
            kLit{0b1111, 0b0001, 0b0010, 0b0100, 0b1000, 0b1001, 0b1010, 0b0000};
        return LedLevel::lit(((unsigned{kLit[n_]} >> i) & 1u) != 0u);
    }

    [[nodiscard]] constexpr LedLevel player_id() const noexcept {
        return LedLevel{n_ > kLastPlayerId ? kNone : n_};
    }

    template <class T>
    [[nodiscard]] constexpr const T& pick(const std::array<T, kLast + 1>& rows) const noexcept {
        return rows[n_];
    }

private:
    constexpr explicit PadNumber(std::uint8_t n) noexcept : n_(n) {}

    std::uint8_t n_ = kNone;
};

struct Colour {
    LedLevel red{};
    LedLevel green{};
    LedLevel blue{};

    [[nodiscard]] constexpr bool dark() const noexcept { return *this == Colour{}; }

    friend constexpr bool operator==(const Colour&, const Colour&) = default;
};

constexpr std::array<Colour, PadNumber::kLast + 1> kDs4Colours{{
    {{0x30}, {0x30}, {0x30}},
    {{0x00}, {0x00}, {0x40}},
    {{0x40}, {0x00}, {0x00}},
    {{0x00}, {0x40}, {0x00}},
    {{0x20}, {0x00}, {0x20}},
    {{0x40}, {0x10}, {0x00}},
    {{0x00}, {0x20}, {0x20}},
    {},
}};

constexpr Colour kDualSenseFree{{128}, {128}, {128}};
constexpr Colour kDualSensePlayer{{0}, {64}, {64}};

enum class LightFamily : std::uint8_t { LightBar, DualShock3, Wiimote, Switch };

struct FamilyRow {
    VidPidKey pad{};
    LightFamily family{};
};

constexpr svc::Vid kSony{0x054C};
constexpr svc::Vid kNintendo{0x057E};
constexpr std::array kFamilies{
    FamilyRow{VidPidKey::of(kSony, svc::Pid{0x05C4}), LightFamily::LightBar},
    FamilyRow{VidPidKey::of(kSony, svc::Pid{0x09CC}), LightFamily::LightBar},
    FamilyRow{VidPidKey::of(kSony, svc::Pid{0x0BA0}), LightFamily::LightBar},
    FamilyRow{VidPidKey::of(kSony, svc::Pid{0x0CE6}), LightFamily::LightBar},
    FamilyRow{VidPidKey::of(kSony, svc::Pid{0x0268}), LightFamily::DualShock3},
    FamilyRow{VidPidKey::of(kNintendo, svc::Pid{0x0306}), LightFamily::Wiimote},
    FamilyRow{VidPidKey::of(kNintendo, svc::Pid{0x0330}), LightFamily::Wiimote},
};

[[nodiscard]] constexpr std::optional<LightFamily> family_of(VidPidKey pad) noexcept {

    constexpr VidPidKey kSwitchFirst = VidPidKey::of(kNintendo, svc::Pid{0x2000});
    constexpr VidPidKey kSwitchLast = VidPidKey::of(kNintendo, svc::Pid{0x20FF});
    if (pad.v >= kSwitchFirst.v && pad.v <= kSwitchLast.v)
        return LightFamily::Switch;
    const auto row = std::ranges::find(kFamilies, pad, &FamilyRow::pad);
    if (row == kFamilies.end())
        return std::nullopt;
    return row->family;
}

using Lamps = std::array<std::string_view, 4>;
constexpr Lamps kDs3Lamps{"::sony1", "::sony2", "::sony3", "::sony4"};
constexpr Lamps kWiimoteLamps{":blue:p0", ":blue:p1", ":blue:p2", ":blue:p3"};
constexpr Lamps kSwitchLamps{":player1", ":player2", ":player3", ":player4"};
constexpr Lamps kSwitchLampsMainline{
    ":green:player-1",
    ":green:player-2",
    ":green:player-3",
    ":green:player-4"
};

void set_lamps(const LedPath& leds, const Lamps& names, PadNumber n) noexcept {
    for (std::size_t i = 0; i < names.size(); ++i)
        (void)leds.set(names[i], n.lamp(i));
}

void set_rgb(const LedPath& leds, const Colour& c) noexcept {
    (void)leds.set(":blue", c.blue);
    (void)leds.set(":green", c.green);
    (void)leds.set(":red", c.red);
}

void set_light_bar(const LedPath& leds, const Colour& c) noexcept {
    if (leds.get(":red"))
        return set_rgb(leds, c);
    auto walk = os::DirWalk::open(leds.directory().c_str());
    if (!walk)
        return;
    while (true) {
        const auto entry = walk->next();
        if (!entry || !*entry)
            return;
        const std::string_view name = (*entry)->name;
        const std::size_t colon = name.find(':');
        if (colon == std::string_view::npos)
            continue;
        const std::string_view led = name.substr(colon);
        if (led != ":rgb:indicator" && led != ":red")
            continue;
        const std::optional<LedPath> bar = leds.beside(name.substr(0, colon));
        if (!bar)
            return;
        if (led == ":red")
            return set_rgb(*bar, c);
        FixedStr<16, StrFit::Clip> rgb{};
        (void)rgb.assign(c.red.text().view());
        (void)rgb.append(" ");
        (void)rgb.append(c.green.text().view());
        (void)rgb.append(" ");
        (void)rgb.append(c.blue.text().view());
        (void)bar->put({.led = led, .file = "/multi_intensity"}, rgb.view());
        (void)bar->set(led, c.dark() ? LedLevel{} : LedLevel::brightest());
        return;
    }
}

void set_switch_lamps(const LedPath& leds, PadNumber n) noexcept {
    constexpr LedLevel kHomeFree{15};
    constexpr LedLevel kHomePlayer{1};
    const LedLevel home = n.none() ? kHomeFree : kHomePlayer;
    if (!leds.set(":home", home))
        (void)leds.set(":blue:player-5", home);
    set_lamps(leds, leds.get(kSwitchLamps[0]) ? kSwitchLamps : kSwitchLampsMainline, n);
}

}

void PadLights::light_(const RosterEntry& e) const noexcept {
    const std::optional<LightFamily> family = family_of(VidPidKey::of(e.vid, e.pid));
    if (!family)
        return;
    const std::optional<LedPath> leds = LedPath::of(
        {.sys_root = sys_root_, .sysfs = e.sysfs.view()}
    );
    if (!leds)
        return;
    const PadNumber n = PadNumber::of(e.player);
    switch (*family) {
        case LightFamily::LightBar:

            if (leds->set(":player_id", n.player_id())) {
                set_light_bar(*leds, n.none() ? kDualSenseFree : kDualSensePlayer);
            } else {
                set_light_bar(*leds, n.pick(kDs4Colours));
            }
            return;
        case LightFamily::DualShock3:
            return set_lamps(*leds, kDs3Lamps, n);
        case LightFamily::Wiimote:
            return set_lamps(*leds, kWiimoteLamps, n);
        case LightFamily::Switch:
            return set_switch_lamps(*leds, n);
    }
}

void PadLights::serve() noexcept {
    TASTY_SEAT_BODY(PadLights);
    if (!reader_.take_if_changed(cell_, scratch_))
        return;
    ShownPads now{};
    std::size_t at = 0;
    for (const std::optional<RosterEntry>& e : scratch_.listed()) {
        const Shown show{
            .path_hash = svc::KeyHash{svc::input::fnv1a_32(e->sysfs.view())},
            .player = e->player
        };
        now[at++] = show;
        if (std::ranges::find(shown_, std::optional<Shown>{show}) == shown_.end())
            light_(*e);
    }
    shown_ = now;
}

}
