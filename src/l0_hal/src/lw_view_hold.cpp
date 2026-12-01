// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/lw_view_hold.h"

#include <utility>

namespace mister::hal {

LwViewHold::LwViewHold(const ProvenLw& lw, LwViewCount& count) noexcept : lw_(lw), count_(count) {
    take_();
}

LwViewHold::LwViewHold(const LwViewHold& o) noexcept : lw_(o.lw_), count_(o.count_) {
    take_();
}

LwViewHold& LwViewHold::operator=(const LwViewHold& o) noexcept {
    if (this == &o)
        return *this;
    give_back_();
    lw_ = o.lw_;
    count_ = o.count_;
    take_();
    return *this;
}

LwViewHold::LwViewHold(LwViewHold&& o) noexcept
    : lw_(std::exchange(o.lw_, {})),
      count_(std::exchange(o.count_, {})) {
    if (count_)
        TASTY_SEAT_BODY(LwViewHold);
}

LwViewHold& LwViewHold::operator=(LwViewHold&& o) noexcept {
    if (this == &o)
        return *this;
    give_back_();
    lw_ = std::exchange(o.lw_, {});
    count_ = std::exchange(o.count_, {});
    return *this;
}

LwViewHold::~LwViewHold() {
    give_back_();
}

void LwViewKeep::operator()(LwViewHold* h) const noexcept {
    delete h;
}

KeptView LwViewHold::kept() const {
    if (!lw_)
        return KeptView{};
    return KeptView{new LwViewHold(*this)};
}

os::MapLength LwViewHold::mapped() const noexcept {
    if (!lw_)
        return os::MapLength{};
    return lw_->mapped();
}

Ex<reg::Block> LwViewHold::at(LwOffset off, LwExtent len) const noexcept {
    if (!lw_)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    TASTY_SEAT_BODY(LwViewHold);
    return lw_->view_at(off, len);
}

void LwViewHold::take_() noexcept {
    if (!count_)
        return;
    TASTY_SEAT_BODY(LwViewHold);
    ++count_->out_;
}

void LwViewHold::give_back_() noexcept {
    if (!count_)
        return;
    TASTY_SEAT_BODY(LwViewHold);
    --count_->out_;
    lw_ = {};
    count_ = {};
}

}
