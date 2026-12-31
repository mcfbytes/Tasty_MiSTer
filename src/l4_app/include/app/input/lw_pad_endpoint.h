// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

#include "app/input/pad_level_sink.h"
#include "app/grant_endpoint.h"
#include "app/pad_grant.h"
#include "app/pad_relay_cell.h"
#include "app/pad_route.h"
#include "hal/pad_block.h"
#include "hal/pad_ident.h"
#include "hal/reg_port.h"
#include "hal/window_reader.h"
#include "hal/window_writer.h"
#include "infra/fixed_ring.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_input.h"
#include "infra/tally.h"
#include "proto/link/lw_pad_encoder.h"
#include "proto/link/pad_event.h"
#include "proto/link/pad_levels.h"
#include "proto/link/pad_ports.h"
#include "proto/pad_masks.h"
#include "proto/paddle_pos.h"
#include "proto/ps2_frame.h"
#include "proto/spinner_delta.h"
#include "svc/types.h"

namespace mister::app::input {

class LwPadEndpoint final : public GrantEndpoint<PadGrant, PadRoute, seat_owner::Input>,
                            public IPadLevelSink {
    TASTY_SEAT_RESIDENT(Input);
    static_assert(
        seat_owner::Input::kSeatDecl == kSeatDecl,
        "the base's owner tag and this endpoint's declaration must agree"
    );

public:
    using Port = hal::IRegWriter<hal::PadBlock>;

    struct Wiring {
        const PadGrantCell& grant;
        PadRouteCell& route;
        PadLeaseCell& lease;
        const PadRelayCell& relay;
        infra::OptRef<Port> port{};
    };

    explicit LwPadEndpoint(Wiring w) noexcept
        : GrantEndpoint<PadGrant, PadRoute, seat_owner::Input>(w.grant, w.lease, w.route),
          w_(std::move(w)) {}

    [[nodiscard]] bool emit(svc::PlayerIndex player, proto::PadMasks masks) noexcept override;
    [[nodiscard]] bool release(svc::PlayerIndex player, svc::JoyMask tested) noexcept override;

    [[nodiscard]] bool stick(
        svc::PlayerIndex player,
        proto::StickSide side,
        proto::StickPos pos
    ) noexcept override;

    [[nodiscard]] bool paddle(svc::PlayerIndex player, proto::PaddlePos pos) noexcept override;

    [[nodiscard]] bool spinner(svc::PlayerIndex player, proto::SpinnerDelta step) noexcept override;

    static constexpr infra::ParkTimeout kEventRetry{1};

    [[nodiscard]] bool keys_bound() const noexcept { return bound() && grant_.body.keys; }

    [[nodiscard]] bool offer(const proto::Ps2Frame& f) noexcept;

    [[nodiscard]] bool takes_event() const noexcept;

    [[nodiscard]] bool events_pending() const noexcept { return !events_.empty() || spins_owed_(); }

    void store_events() noexcept;

    [[nodiscard]] infra::Tally bind_count() const noexcept { return tally_.binds; }

    [[nodiscard]] infra::Tally gate_end_count() const noexcept { return gate_ends_; }

    [[nodiscard]] const PadRoute& route() const noexcept { return tally_; }

private:
    using Base = GrantEndpoint<PadGrant, PadRoute, seat_owner::Input>;
    static_assert(
        std::is_same_v<PadLeaseCell, Base::LeaseCell>,
        "the route's lease cell is the base's lease cell"
    );
    void prepare_hook_(const PadGrant& g) noexcept override;
    [[nodiscard]] bool arm_hook_(const PadGrant& g) noexcept override;
    void bind_hook_(const PadGrant& g) noexcept override;
    void bound_hook_() noexcept override;
    void answer_hook_(proto::BuildGeneration) noexcept override;
    void unbind_hook_() noexcept override;
    void serve_bound_() noexcept override;
    [[nodiscard]] bool idle_bound_hook_() const noexcept override;

    [[nodiscard]] bool apply_relay_(bool binding) noexcept;

    void store_() noexcept;

    void set_level_(svc::PlayerIndex player, svc::JoyMask composed, bool new_dir) noexcept;

    void store_stick_(svc::PlayerIndex port, proto::StickSide side, proto::StickPos pos) noexcept;
    [[nodiscard]] Port& port_() noexcept;

    [[nodiscard]] bool drop_gated_() noexcept;

    void store_spins_() noexcept;
    [[nodiscard]] bool spins_owed_() const noexcept;

    void drain_events_() noexcept;

    void drop_oldest_mouse_() noexcept;

    static constexpr std::size_t kPendingEvents = 32;
    static constexpr unsigned kStatReads = 4;

    Wiring w_;
    std::optional<hal::WindowWriter<hal::PadBlock, seat_owner::Input>> block_{};

    std::optional<hal::WindowReader<hal::PadIdent, seat_owner::Input>> stat_{};
    infra::FixedRing<proto::link::PadEvent, kPendingEvents> events_{};
    std::size_t queued_mice_ = 0;
    std::size_t held_ = 0;
    std::optional<proto::link::LwPadEncoder> pads_{};

    infra::
        IndexedArray<std::optional<proto::SpinnerDelta>, proto::link::kPadPorts, svc::PlayerIndex>
            spins_{};

    infra::IndexedArray<svc::JoyMask, proto::link::kPadPorts, svc::PlayerIndex> live_{};

    infra::IndexedArray<infra::Tally, proto::link::PadLevels::kCount, proto::link::PadLevels::Slot>
        seen_{};
    bool gated_ = false;
    infra::Tally gate_ends_{};
    bool unpublished_ = false;
    infra::Tally refused_before_{};
    infra::Tally stores_before_{};
};

}
