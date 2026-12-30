// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <utility>

#include "app/notice.h"
#include "infra/inplace_vector.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app {

class NoticeList {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::size_t kRoom = 8;
    using Batch = infra::InplaceVector<Notice, kRoom>;

    void add(const Notice& notice) noexcept {
        if (waiting_.try_push_back(notice) == nullptr)
            dropped_.add();
    }

    [[nodiscard]] Batch take() noexcept { return std::exchange(waiting_, Batch{}); }

    [[nodiscard]] infra::Tally dropped() const noexcept { return dropped_; }

private:
    Batch waiting_{};
    infra::Tally dropped_{};
};

}
