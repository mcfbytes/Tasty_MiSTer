// SPDX-License-Identifier: GPL-3.0-or-later
#include "tasty_return_home.h"

#include <utility>

namespace mister::fw {

ReturnHome::ReturnHome(const HomeLane::Bind& bind) noexcept {
    HomeLane::bind(bind);
}

const TastyOwnerLock& ReturnHome::adopt(TastyOwnerLock lock) noexcept {
    lock_ = std::move(lock);
    return *lock_;
}

ReturnHome::~ReturnHome() noexcept {
    if (lock_)
        lock_->release();
    HomeLane::launch();
    HomeLane::unbind();
}

}
