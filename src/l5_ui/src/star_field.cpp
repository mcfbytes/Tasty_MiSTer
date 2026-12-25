// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/star_field.h"

#include <algorithm>

namespace mister::ui {

namespace {

constexpr std::uint32_t kFieldColumns = 228;
constexpr std::uint32_t kFieldLines = 128;
constexpr std::uint32_t kPixel = 16;
constexpr std::uint32_t kSlowest = 3;
constexpr std::uint32_t kPaces = 8;

}

StarField::Dice::Dice(Time seed) noexcept
    : engine_(static_cast<std::minstd_rand::result_type>(seed.time_since_epoch().count())) {}

std::uint32_t StarField::Dice::below(std::uint32_t sides) noexcept {
    return static_cast<std::uint32_t>(engine_() % sides);
}

StarField::Star StarField::Star::scattered(Dice& dice) noexcept {
    Star star{};
    star.across_ = dice.below(kFieldColumns) * kPixel;
    star.line_ = dice.below(kFieldLines);
    star.pace_ = dice.below(kPaces) + kSlowest;
    return star;
}

void StarField::Star::step(Dice& dice) noexcept {
    if (across_ >= pace_) {
        across_ -= pace_;
        return;
    }
    across_ = kFieldColumns * kPixel;
    line_ = dice.below(kFieldLines);
    pace_ = dice.below(kPaces) + kSlowest;
}

OsdBackdrop::Pixel StarField::Star::at() const noexcept {
    return OsdBackdrop::Pixel{
        .column = app::InfoSpan{across_ / kPixel},
        .line = app::InfoSpan{line_}
    };
}

void StarField::open(Time now) noexcept {
    TASTY_SEAT_BODY(StarField);
    dice_ = Dice{now};
    for (Star& star : stars_)
        star = Star::scattered(dice_);
    step_();
    due_ = os::Deadline::at_point(now + kStep);
}

bool StarField::tick(Time now) noexcept {
    TASTY_SEAT_BODY(StarField);
    if (!due_.expired_at(now))
        return false;
    step_();

    due_ = os::Deadline::at_point(std::max(due_.at() + kStep, now));
    return true;
}

void StarField::plot(OsdBackdrop& out) const noexcept {
    TASTY_SEAT_BODY(StarField);
    for (const Star& star : stars_)
        out.plot(star.at());
}

void StarField::step_() noexcept {
    for (Star& star : stars_)
        star.step(dice_);
}

}
