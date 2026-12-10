// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_knobs.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <string_view>

#include "svc/config_snapshot.h"

namespace mister::ui {
namespace {

struct StepName {
    char upper;
    char lower;
    MenuLockKnobs::Step step;
};

using Step = MenuLockKnobs::Step;
constexpr auto kStepNames = std::to_array<StepName>({
    {'U', 'u', Step::Up},
    {'D', 'd', Step::Down},
    {'L', 'l', Step::Left},
    {'R', 'r', Step::Right},
    {'A', 'a', Step::A},
    {'B', 'b', Step::B},
});

[[nodiscard]] MenuLockKnobs lock_of(
    std::string_view letters,
    std::chrono::seconds unlocked_for
) noexcept {
    MenuLockKnobs k{};
    k.unlocked_for = unlocked_for;
    for (const char c : letters) {
        const auto name = std::ranges::find_if(kStepNames, [c](const StepName& n) {
            return c == n.upper || c == n.lower;
        });
        if (name == kStepNames.end() || !k.add(name->step)) {
            return MenuLockKnobs{.unlocked_for = unlocked_for};
        }
    }
    return k;
}

}

MenuKnobs menu_knobs_of(const svc::ConfigSnapshot& cfg) noexcept {
    const auto& v = cfg.values();
    MenuKnobs k{};
    k.viewport.lookahead = v.lookahead != 0;
    k.viewport.browse_expand = v.browse_expand != 0;
    k.hide_datecode = v.rbf_hide_datecode != 0;
    k.info.video = std::chrono::seconds{v.video_info};
    k.info.controller = std::chrono::seconds{v.controller_info};
    k.lock = lock_of(std::string_view{v.osd_lock}, std::chrono::seconds{v.osd_lock_time});
    return k;
}

}
