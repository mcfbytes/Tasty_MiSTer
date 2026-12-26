// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/link_rx_channel.h"
#include "app/owed_save_bind.h"
#include "app/save_load_cell.h"
#include "cores/save_load.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::app {

class OwedSaveLoad {
    TASTY_SEAT_RESIDENT(RT);

public:
    OwedSaveLoad(SaveLoadCell& cell, LinkRxChannel<SeatTag::Main>& rx) noexcept : owed_(cell, rx) {}

    OwedSaveLoad(const OwedSaveLoad&) = delete;
    OwedSaveLoad& operator=(const OwedSaveLoad&) = delete;
    OwedSaveLoad(OwedSaveLoad&&) = delete;

    [[nodiscard]] bool owed() const noexcept { return owed_.owed(); }

    [[nodiscard]] proto::SlotIndex slot() const noexcept { return slot_; }

    [[nodiscard]] bool awaits(proto::SlotIndex slot) const noexcept {
        return owed() && slot_ == slot;
    }

    void arm(proto::ActKey act, proto::SlotIndex slot, proto::FileSize whole) noexcept {
        owed_.arm(act, cores::SaveLoad{});
        slot_ = slot;
        whole_ = whole;
    }

    void note_read(proto::FileSize run) noexcept {
        if (run >= whole_)
            answer(cores::SaveLoadVerdict::Loaded);
    }

    void answer(cores::SaveLoadVerdict v) noexcept { owed_.answer(v, cores::SaveLoad{}); }

    void strand() noexcept { owed_.strand(); }

private:
    OwedAnswer<SaveLoadCell, cores::SaveLoadVerdict::NotLoading> owed_;
    proto::SlotIndex slot_{};
    proto::FileSize whole_{};
};

}
