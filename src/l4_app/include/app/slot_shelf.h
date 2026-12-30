// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/mount_ask.h"
#include "app/remembered_path.h"
#include "app/slot_holding.h"
#include "app/slot_occupancy.h"
#include "infra/seat.h"
#include "proto/conf_str.h"
#include "proto/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class SlotShelf {
    TASTY_SEAT_RESIDENT(Main);

public:
    SlotShelf(const svc::Vfs& vfs, SlotOccupancyCell& cell) noexcept : vfs_(vfs), cell_(cell) {}

    SlotShelf(const SlotShelf&) = delete;
    SlotShelf& operator=(const SlotShelf&) = delete;

    void reset(
        const proto::ConfStr& cs,
        proto::BindGeneration conf_gen,
        const RememberedStem& stem
    );

    void hold(
        proto::FileRowId row,
        SlotSource source,
        std::string_view path,
        const RememberedStem& stem
    );

    void settle(const MountAsk& ask, bool held, const RememberedStem& stem);

    void put_back(const SlotHolding& before, const RememberedStem& stem);

    [[nodiscard]] SlotOccupancy holdings() const noexcept { return held_; }

private:
    void place_(SlotHolding next, const RememberedStem& stem);

    const svc::Vfs& vfs_;
    SlotOccupancyCell& cell_;
    SlotOccupancy held_{};
};

}
