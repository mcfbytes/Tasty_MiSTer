// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/block_line.h"
#include "app/evt_grant.h"
#include "app/evt_route.h"
#include "app/evt_taker.h"
#include "app/grant_endpoint.h"
#include "hal/ocram.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "os/epoll_set.h"

namespace mister::app {

class EvtPump final : public GrantEndpoint<EvtGrant, EvtRoute, seat_owner::Io> {
    TASTY_SEAT_RESIDENT(Io);
    static_assert(
        seat_owner::Io::kSeatDecl == kSeatDecl,
        "the base's owner tag and this pump's declaration must agree"
    );

public:
    struct Wiring {
        const EvtGrantCell& grant;
        EvtRouteCell& route;
        EvtLeaseCell& lease;
        infra::OptRef<const os::EpollSet> doorbells{};
    };

    struct Pass {
        bool rang = false;
        infra::OptRef<IEvtTaker> replies{};
        std::optional<hal::ocram::Ring> behind{};
    };

    explicit EvtPump(const Wiring& w) noexcept;

    void take_slots(IEvtTaker& slots) noexcept { slots_ = infra::OptRef<IEvtTaker>{slots}; }

    void take_notices(IEvtTaker& notices) noexcept { notices_ = infra::OptRef<IEvtTaker>{notices}; }

    void take_disk(IEvtTaker& disk) noexcept { disk_ = infra::OptRef<IEvtTaker>{disk}; }

    [[nodiscard]] bool adopt(hal::ocram::Nonce session) noexcept;
    [[nodiscard]] bool rang() const noexcept;
    [[nodiscard]] bool notices_bound() const noexcept;

    [[nodiscard]] bool open_line(hal::ocram::Nonce session) noexcept;

    void enable_line(hal::ocram::Nonce session, bool on) noexcept;

    void await(hal::ocram::Nonce session, std::optional<hal::ocram::LaneArg::Tag> tag) noexcept;

    [[nodiscard]] bool drain(hal::ocram::Nonce session, const Pass& pass) noexcept;

    [[nodiscard]] bool blocked() const noexcept { return blocked_; }

    void on_pause() noexcept;
    void on_resume() noexcept;
    void let_go() noexcept;

    void on_stop() noexcept {
        TASTY_SEAT_BODY(EvtPump);
        GrantEndpoint::on_stop();
    }

    [[nodiscard]] bool idle() const noexcept {
        TASTY_SEAT_BODY(EvtPump);
        return GrantEndpoint::idle();
    }

    [[nodiscard]] bool quiescent() const noexcept {
        TASTY_SEAT_BODY(EvtPump);
        return idle();
    }

    [[nodiscard]] infra::ParkTimeout poll_period() const noexcept {
        TASTY_SEAT_BODY(EvtPump);
        return infra::kForever;
    }

    [[nodiscard]] const EvtRoute& route() const noexcept { return tally_; }

private:
    using Base = GrantEndpoint<EvtGrant, EvtRoute, seat_owner::Io>;

    void prepare_hook_(const EvtGrant& g) noexcept override;
    [[nodiscard]] bool arm_hook_(const EvtGrant& g) noexcept override;

    void bind_hook_(const EvtGrant&) noexcept override {}

    void bound_hook_() noexcept override {}

    void answer_hook_(proto::BuildGeneration) noexcept override { publish_(); }

    void unbind_hook_() noexcept override;

    void serve_bound_() noexcept override {}

    [[nodiscard]] bool idle_bound_hook_() const noexcept override { return true; }

    [[nodiscard]] EvtTake offer_(const EvtRecord& rec, infra::OptRef<IEvtTaker> replies) noexcept;
    [[nodiscard]] EvtTake hand_(infra::OptRef<IEvtTaker> taker, const EvtRecord& rec) noexcept;

    Wiring w_;
    std::optional<EvtReader> reader_{};
    BlockLine<seat_owner::Io> line_{};
    infra::OptRef<IEvtTaker> slots_{};
    infra::OptRef<IEvtTaker> notices_{};
    infra::OptRef<IEvtTaker> disk_{};
    hal::ocram::Nonce session_{};
    std::optional<hal::ocram::LaneArg::Tag> awaited_{};
    bool line_on_ = false;
    bool unarmed_ = false;
    bool pause_owed_ = false;
    bool blocked_ = false;
};

}
