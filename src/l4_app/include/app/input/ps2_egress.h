// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/input_key_counts.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/diag_log.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/frame_drops.h"
#include "proto/ps2_keyboard.h"
#include "proto/ps2_mouse.h"
#include "svc/input_gates.h"

namespace mister::app {
template <SeatTag Seat>
class LinkTxChannel;
}

namespace mister::cores {
class IInputSink;
}

namespace mister::app::input {

class LwPadEndpoint;

class Ps2Egress {
    TASTY_SEAT_RESIDENT(Input);

public:
    struct Flushed {
        bool framed = false;
        svc::InputGates gates{};
    };

    struct Carrier {
        LinkTxChannel<SeatTag::Input>& inbox;
        infra::OptRef<LwPadEndpoint> lw{};
    };

    Ps2Egress(xthread::Counter& activity, xthread::DiagLog& diag) noexcept
        : activity_(activity),
          diag_(diag) {}

    Ps2Egress(const Ps2Egress&) = delete;
    Ps2Egress& operator=(const Ps2Egress&) = delete;

    [[nodiscard]] Flushed flush_ps2_frames_(
        bool muted,
        const svc::InputGates& gates,
        InputKeyCounts& keys,
        proto::Ps2Keyboard& kbd,
        proto::Ps2Mouse& mouse,
        Carrier to
    );

    [[nodiscard]] bool flush_sink_frames(cores::IInputSink& sink, Carrier to) noexcept;

    [[nodiscard]] svc::InputGates sweep_dropped_keys_(
        const svc::InputGates& gates,
        InputKeyCounts& keys,
        proto::Ps2Keyboard& kbd
    ) noexcept;

    void note_dropped_mouse_(const proto::Ps2Mouse& mouse) noexcept;

private:
    [[nodiscard]] static bool has_room_(bool lw, const Carrier& to) noexcept;

    xthread::Counter& activity_;
    xthread::DiagLog& diag_;
    proto::FrameDrops wm_frame_drops_{};
    proto::FrameDrops wm_mouse_drops_{};
    bool sweep_owed_ = false;
};

}
