// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "app/echo_rate.h"
#include "app/grant_endpoint.h"
#include "app/load_window.h"
#include "app/load_window_map.h"
#include "app/stage_grant.h"
#include "app/stage_route.h"
#include "cores/staged_copy.h"
#include "hal/fpga_aperture.h"
#include "hal/reg_port.h"
#include "hal/window_port.h"
#include "hal/word_cell.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_main.h"
#include "os/deadline.h"
#include "proto/stage_seq.h"

namespace mister::app {

class LwStageEndpoint final : public GrantEndpoint<StageGrant, StageRoute, seat_owner::Main>,
                              public cores::IStagedCopy {
    TASTY_SEAT_RESIDENT(Main);
    static_assert(
        seat_owner::Main::kSeatDecl == kSeatDecl,
        "the base's owner tag and this endpoint's declaration must agree"
    );

public:
    using Port = hal::IRegPort<hal::WordCell>;

    static constexpr EchoRate kCopy{std::chrono::seconds{2}, std::chrono::milliseconds{1000}};

    struct Wiring {
        const StageGrantCell& grant;
        StageRouteCell& route;
        StageLeaseCell& lease;
        ILoadWindowMap<seat_owner::Main>& map;
        hal::FpgaAperture aperture;
        infra::OptRef<Port> doorbell{};
        infra::OptRef<Port> done{};
    };

    explicit LwStageEndpoint(const Wiring& w) noexcept
        : GrantEndpoint<StageGrant, StageRoute, seat_owner::Main>(w.grant, w.lease),
          w_(w) {}

    [[nodiscard]] Ex<void> post(
        const cores::StagedRun& run,
        os::RawMonotonicClock::time_point now
    ) override;
    [[nodiscard]] Ex<bool> poll(os::RawMonotonicClock::time_point now) override;

    [[nodiscard]] bool awaiting() const noexcept { return posted_.posted(); }

    [[nodiscard]] const StageRoute& route() const noexcept { return tally_; }

    [[nodiscard]] proto::StageSeq seq() const noexcept { return seq_; }

private:
    using Base = GrantEndpoint<StageGrant, StageRoute, seat_owner::Main>;
    void publish_hook_(const StageRoute& r) noexcept override;
    void prepare_hook_(const StageGrant& g) noexcept override;
    [[nodiscard]] bool arm_hook_(const StageGrant& g) noexcept override;

    void bind_hook_(const StageGrant&) noexcept override {}

    void bound_hook_() noexcept override { publish_(); }

    void answer_hook_(proto::BuildGeneration gen) noexcept override;
    void unbind_hook_() noexcept override;

    void serve_bound_() noexcept override {}

    [[nodiscard]] bool idle_bound_hook_() const noexcept override { return !posted_.posted(); }

    [[nodiscard]] Port& doorbell_port_() noexcept;
    [[nodiscard]] Port& done_port_() noexcept;

    [[nodiscard]] Error fail_(Error why) noexcept;

    Wiring w_;
    std::optional<hal::WindowPort<hal::WordCell, seat_owner::Main>> doorbell_{};
    std::optional<hal::WindowPort<hal::WordCell, seat_owner::Main>> done_{};
    std::optional<LoadWindow<seat_owner::Main>> window_{};
    proto::StageSeq seq_{};
    proto::StageSeq posted_{};
    os::Deadline due_{os::Deadline::immediate()};
};

}
