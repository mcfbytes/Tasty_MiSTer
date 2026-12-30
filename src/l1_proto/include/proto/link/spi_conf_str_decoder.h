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
#include "proto/link/wire.h"
#include "proto/link_event.h"
#include "proto/link_port.h"
#include "proto/link_router.h"
#include "proto/types.h"

namespace mister::proto::link {

class SpiConfStrDecoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    using Port = LinkPort<LinkEvent::ConfStr>;

    SpiConfStrDecoder(CoreSession& session, ILinkRouter& router, BindGeneration gen) noexcept
        : session_(session),
          gen_(gen),
          out_(router) {}

    void bind_generation(BindGeneration gen) noexcept { gen_ = gen; }

    void service(Wire& wire) noexcept;

    [[nodiscard]] bool active() const noexcept { return session_.conf_str_window_open(); }

    [[nodiscard]] infra::Tally reads() const noexcept { return reads_; }

    [[nodiscard]] infra::Tally intern_refusals() const noexcept { return intern_refusals_; }

    [[nodiscard]] infra::Tally lost() const noexcept { return lost_; }

    [[nodiscard]] infra::Tally accept_refusals() const noexcept { return accept_refusals_; }

private:
    [[nodiscard]] Ex<std::size_t> read_(hal::ISpiTransport& link) noexcept;
    void deliver_(Wire& wire) noexcept;
    void refuse_(Errc code) noexcept;

    CoreSession& session_;
    BindGeneration gen_;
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
