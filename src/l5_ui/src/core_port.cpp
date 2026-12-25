// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/core_port.h"

#include <utility>

namespace mister::ui {

CorePort::CorePort(Wiring wiring) noexcept
    : wiring_(std::move(wiring)),
      occupancy_scratch_(std::make_unique<app::SlotOccupancy>()),
      choice_scratch_(std::make_unique<app::LoadChoiceAsk>()),
      config_scratch_(std::make_unique<app::ConfigValueImage>()) {}

bool CorePort::pump() noexcept {
    TASTY_SEAT_BODY(CorePort);
    bool moved = false;
    if (wiring_.occupancy
        && occupancy_reader_.take_if_changed(*wiring_.occupancy, *occupancy_scratch_)) {
        if (!occupancy_)
            occupancy_ = std::make_unique<app::SlotOccupancy>();
        std::swap(occupancy_, occupancy_scratch_);
        moved = true;
    }
    if (wiring_.choice && choice_reader_.take_if_changed(*wiring_.choice, *choice_scratch_)) {
        if (!choice_)
            choice_ = std::make_unique<app::LoadChoiceAsk>();
        std::swap(choice_, choice_scratch_);
        moved = true;
    }
    if (wiring_.uart) {
        if (auto v = uart_reader_.take_if_changed(*wiring_.uart)) {
            uart_ = *v;
            moved = true;
        }
    }
    if (wiring_.save_states) {
        if (auto f = states_reader_.take_if_changed(*wiring_.save_states)) {
            moved = moved || !states_ || states_->live != f->live;
            states_ = *f;
        }
    }

    if (wiring_.config_value
        && config_reader_.take_if_changed(*wiring_.config_value, *config_scratch_)) {
        if (!config_)
            config_ = std::make_unique<app::ConfigValueImage>();
        std::swap(config_, config_scratch_);
    }
    return moved;
}

bool CorePort::pending() const noexcept {
    TASTY_SEAT_BODY(CorePort);
    return (wiring_.occupancy && occupancy_reader_.unread(*wiring_.occupancy))
        || (wiring_.choice && choice_reader_.unread(*wiring_.choice))
        || (wiring_.uart && uart_reader_.unread(*wiring_.uart))
        || (wiring_.save_states && states_reader_.unread(*wiring_.save_states));
}

std::optional<app::SlotHolding> CorePort::holding(
    proto::FileRowId row,
    proto::BindGeneration drawn
) const noexcept {
    TASTY_SEAT_BODY(CorePort);
    if (!occupancy_ || occupancy_->conf_gen != drawn)
        return std::nullopt;
    const auto held = occupancy_->holding(row);
    if (!held)
        return std::nullopt;
    return *held;
}

bool CorePort::choice_unopened() const noexcept {
    TASTY_SEAT_BODY(CorePort);
    return choice_ && choice_->asked && choice_->asked != opened_ && !choice_->offered().empty();
}

bool CorePort::savestate_live() const noexcept {
    TASTY_SEAT_BODY(CorePort);
    return states_ && states_->live;
}

std::span<const std::byte> CorePort::config_value() const noexcept {
    TASTY_SEAT_BODY(CorePort);
    return config_ ? config_->view() : std::span<const std::byte>{};
}

}
