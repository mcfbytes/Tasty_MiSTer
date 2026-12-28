// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "hal/spi_transport.h"
#include "infra/indexed_array.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/link_event.h"
#include "proto/link_port.h"
#include "proto/link_router.h"
#include "proto/link/wire.h"
#include "proto/session_live.h"
#include "proto/types.h"
#include "proto/user_io/poll_frame.h"
#include "proto/user_io/poll_params.h"
#include "proto/user_io/poll_shape.h"
#include "reactor/link_decoder_decl.h"

namespace mister::proto::link {

using reactor::LinkDecoderDecl;
inline constexpr auto kHostPollRows = std::to_array<LinkDecoderDecl>({
    {"link.info_poll",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{100},
     reactor::RoundClaim::Never},
    {"link.rumble_poll",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
    {"link.f12_mod_poll",
     reactor::Cause::None,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
    {"link.kbd_controller_poll",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
    {"link.change_counter_poll",
     reactor::Cause::Tick,
     nullptr,
     reactor::kEveryRound,
     reactor::RoundClaim::Never},
    {"link.wheel_force_poll",
     reactor::Cause::Tick,
     nullptr,
     std::chrono::milliseconds{8},
     reactor::RoundClaim::Never},
});
static_assert(kHostPollRows.size() == user_io::kPollShapes.size(), "one census row per poll shape");

consteval bool start_rows_have_no_cause() {
    for (std::size_t i = 0; i < user_io::kPollShapes.size(); ++i) {
        const bool at_start = user_io::kPollShapes[i].cadence == user_io::Cadence::SessionStart;
        if (at_start != (kHostPollRows[i].cause == reactor::Cause::None))
            return false;
    }
    return true;
}

static_assert(start_rows_have_no_cause(), "a session-start row is never dispatched by the census");

class PollReader {
    TASTY_SEAT_RESIDENT(RT);

public:
    using Port = LinkPort<LinkEvent::PolledWord, LinkEvent::PolledFrame>;

    PollReader(
        ILinkRouter& router,
        const ISessionLive& live,
        user_io::IPollParams& params,
        user_io::PollShape shape
    ) noexcept
        : live_(live),
          params_(params),
          shape_(shape),
          out_(router) {}

    void service(Wire& wire) noexcept;

    void start_beat(Wire& wire) noexcept;

    [[nodiscard]] bool active() const noexcept { return armed_ && live_.session_live(); }

    void arm(bool declared, BindGeneration gen) noexcept;

    [[nodiscard]] reactor::LinkDecoderDecl census_row(
        const reactor::ILinkDecoder& impl
    ) const noexcept;

    [[nodiscard]] bool armed() const noexcept { return armed_; }

    [[nodiscard]] user_io::PollShape shape() const noexcept { return shape_; }

    [[nodiscard]] infra::Tally polls() const noexcept { return polls_; }

    [[nodiscard]] infra::Tally pushes() const noexcept { return pushes_; }

    [[nodiscard]] infra::Tally declined() const noexcept { return declined_; }

    [[nodiscard]] infra::Tally errors() const noexcept { return errors_; }

    [[nodiscard]] hal::LinkWord mirror(PollParam param) const noexcept {
        const auto word = mirror_.find(param);
        return word ? *word : hal::LinkWord{};
    }

private:
    void issue_(hal::ISpiTransport& link, const user_io::PollShapeRow& row) noexcept;
    void beat_(
        hal::ISpiTransport& link,
        const user_io::PollShapeRow& row,
        PollParam param
    ) noexcept;

    void frame_beat_(
        hal::ISpiTransport& link,
        const user_io::PollShapeRow& row,
        const user_io::PollFrameShape& frame,
        PollParam param
    ) noexcept;
    void push_frame_(
        user_io::PollShape shape,
        PollParam param,
        const user_io::PollFrame& frame
    ) noexcept;
    [[nodiscard]] bool push_(
        user_io::PollShape shape,
        PollParam param,
        hal::LinkWord word
    ) noexcept;

    const ISessionLive& live_;
    user_io::IPollParams& params_;
    user_io::PollShape shape_;
    Port out_;
    bool armed_ = false;
    BindGeneration gen_{};
    infra::IndexedArray<hal::LinkWord, kMaxPollParams, PollParam> mirror_{};
    infra::Tally polls_{};
    infra::Tally pushes_{};
    infra::Tally declined_{};
    infra::Tally errors_{};
};

}
