// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "infra/error.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/prelude.h"
#include "hal/spi_transport.h"
#include "proto/link/core_session.h"
#include "proto/link_event.h"
#include "proto/link_port.h"
#include "proto/link_router.h"
#include "proto/types.h"

namespace mister::proto::link {

class SpiConfStrDecoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    using Port = LinkPort<LinkEvent::ConfStr>;

    SpiConfStrDecoder(
        hal::ISpiTransport& link,
        CoreSession& session,
        ILinkRouter& router,
        const BindGeneration& gen
    ) noexcept
        : link_(link),
          session_(session),
          gen_(gen),
          out_(router) {}

    void service() noexcept;

    [[nodiscard]] bool active() const noexcept { return session_.conf_str_window_open(); }

    [[nodiscard]] infra::Tally reads() const noexcept { return reads_; }

    [[nodiscard]] infra::Tally intern_refusals() const noexcept { return intern_refusals_; }

    [[nodiscard]] infra::Tally lost() const noexcept { return lost_; }

    [[nodiscard]] infra::Tally accept_refusals() const noexcept { return accept_refusals_; }

private:
    [[nodiscard]] Ex<std::size_t> read_() noexcept;
    void deliver_() noexcept;
    void refuse_(Errc code) noexcept;

    hal::ISpiTransport& link_;
    CoreSession& session_;
    const BindGeneration& gen_;
    Port out_;

    std::array<std::uint8_t, CoreSession::kConfStrCap - 1> buf_{};

    std::size_t pending_len_ = 0;
    bool pending_ = false;
    BindGeneration pending_gen_{};
    infra::Tally reads_{};
    infra::Tally intern_refusals_{};
    infra::Tally lost_{};
    infra::Tally accept_refusals_{};
};

}
