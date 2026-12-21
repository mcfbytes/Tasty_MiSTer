// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/hd_look.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::ui {

class OsdStylePreference final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit OsdStylePreference(bool hd, app::HdLook look = {}) noexcept : hd_(hd), look_(look) {}

    bool hd() const noexcept {
        TASTY_SEAT_BODY(OsdStylePreference);
        return hd_;
    }

    void choose_classic() noexcept {
        TASTY_SEAT_BODY(OsdStylePreference);
        hd_ = false;
        classic_choices_.add();
    }

    void choose_hd() noexcept {
        TASTY_SEAT_BODY(OsdStylePreference);
        hd_ = true;
        hd_choices_.add();
    }

    void boot_hd(bool hd) noexcept { hd_ = hd; }

    void boot_look(app::HdLook look) noexcept { look_ = look; }

    app::HdLook look() const noexcept {
        TASTY_SEAT_BODY(OsdStylePreference);
        return look_;
    }

    void choose_look(app::HdLookField field, std::uint8_t value) noexcept {
        TASTY_SEAT_BODY(OsdStylePreference);
        look_ = app::hd_look_with(look_, field, value);
        look_choices_.add();
    }

    infra::Tally classic_choices() const noexcept { return classic_choices_; }

    infra::Tally hd_choices() const noexcept { return hd_choices_; }

    infra::Tally look_choices() const noexcept { return look_choices_; }

private:
    bool hd_;
    app::HdLook look_;
    infra::Tally classic_choices_{};
    infra::Tally hd_choices_{};
    infra::Tally look_choices_{};
};

}
