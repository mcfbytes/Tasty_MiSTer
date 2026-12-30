// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/core_input_facts.h"
#include "app/input/capture_arm.h"
#include "app/input/bt_idle_cell.h"
#include "app/input/capture_frame.h"
#include "app/input/input_notice.h"
#include "app/input/capture_hit.h"
#include "app/input/device_roster.h"
#include "app/input/held_keys_cell.h"
#include "app/input/input_decode.h"
#include "app/input/input_emit.h"
#include "app/input/joycon_ask_cell.h"
#include "app/input/input_gates_cell.h"
#include "app/input/key_focus.h"
#include "app/input/rumble_players_cell.h"
#include "app/input/wheel_players_cell.h"
#include "app/link_tx_channel.h"
#include "boot_parts.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/coalesced_kick.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/wake_flag.h"

namespace mister::fw {

struct InputWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit InputWires(const BootParts& plat) noexcept;
    InputWires(const InputWires&) = delete;
    InputWires& operator=(const InputWires&) = delete;

    app::input::KeyFocusCell key_focus_{};
    app::input::InputGatesCell gates_cell_{};
    xthread::Counter activity_{};
    app::CoreInputCell core_facts_{};
    app::input::CaptureArmCell capture_arm_{};
    app::input::CaptureHitCell capture_hit_{};
    app::input::RumblePlayersCell rumble_players_{};
    app::input::WheelPlayersCell wheel_players_{};

    app::input::DeviceRosterCell device_roster_{};
    app::input::CaptureFrameCell capture_frame_{};
    app::input::BtIdleCell bt_idle_{};
    xthread::WakeFlag players_reset_{};

    app::input::InputNoticeCell input_notice_{};

    app::input::HeldKeysCell held_keys_{};

    app::input::InputDecode::CountsCell decode_counts_{};

    app::input::InputEmitCells emit_cells_{};

    app::input::JoyConAskCell joycon_ask_{};

    app::LinkTxChannel<SeatTag::Input> input_inbox_;
    xthread::CoalescedKick<SeatTag::Input, SeatTag::RT> rt_input_kick_;
};

}
