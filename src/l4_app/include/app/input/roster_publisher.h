// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/device_roster.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/input/input_service_counts.h"
#include "svc/input/key_list.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputService;
}

namespace mister::app::input {

class RosterPublisher {
    TASTY_SEAT_RESIDENT(Input);

public:
    explicit RosterPublisher(infra::OptRef<DeviceRosterCell> cell) noexcept : cell_(cell) {}

    void owe() noexcept { owed_ = true; }

    void set_unique_rows(const svc::input::KeyList& rows) noexcept;

    void refresh(const svc::input::InputService& svc) noexcept;

private:
    void publish_(const svc::input::InputService& svc) noexcept;

    infra::OptRef<DeviceRosterCell> cell_;
    svc::input::KeyList unique_rows_{};
    DeviceRoster image_{};
    bool owed_ = true;
    infra::IndexedArray<svc::input::SlotHashes, svc::kMaxPlayers, svc::PlayerIndex> slots_{};
};

}
