// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/seat.h"
#include "infra/prelude.h"
#include "hal/spi_transport.h"
#include "proto/link/fio_bracket.h"
#include "proto/link_frame.h"
#include "proto/session_params.h"
#include "proto/types.h"

namespace mister::proto::link {

class DownloadSession {
    TASTY_SEAT_RESIDENT(RT);

public:
    [[nodiscard]] static Ex<DownloadSession> begin(hal::ISpiTransport& link, IoIndex index);

    [[nodiscard]] static Ex<DownloadSession> begin(
        hal::ISpiTransport& link,
        WideIoIndex index,
        const SessionParams& params = {}
    );

    [[nodiscard]] static Ex<DownloadSession> open(
        hal::ISpiTransport& link,
        WideIoIndex index,
        AuxValue address
    );

    DownloadSession(DownloadSession&& o) noexcept
        : bracket_(std::move(o.bracket_)),
          posted_(std::exchange(o.posted_, false)),
          dat_(o.dat_),
          dat_held_(std::exchange(o.dat_held_, false)) {}

    DownloadSession& operator=(DownloadSession&&) = delete;

    [[nodiscard]] Ex<void> write(hal::ISpiTransport& link, std::span<const std::uint8_t> data);
    [[nodiscard]] Ex<void> write(
        hal::ISpiTransport& link,
        std::span<const std::uint8_t> data,
        hal::Width w
    );

    [[nodiscard]] Ex<std::size_t> write_taken(
        hal::ISpiTransport& link,
        std::span<const std::uint8_t> data
    );

    [[nodiscard]] Ex<void> end(hal::ISpiTransport& link);

    [[nodiscard]] Ex<bool> end_or_post(hal::ISpiTransport& link);

    [[nodiscard]] Ex<void> post(hal::ISpiTransport& link, std::span<const hal::LinkWord> words);

    [[nodiscard]] Ex<bool> settle(hal::ISpiTransport& link, std::span<const hal::LinkWord> tail);

    void abandon(hal::ISpiTransport& link) noexcept;

    [[nodiscard]] bool posted() const noexcept { return posted_; }

    [[nodiscard]] Ex<void> open_dat(hal::ISpiTransport& link, hal::Width w);
    [[nodiscard]] Ex<void> feed(hal::ISpiTransport& link, std::span<const std::uint8_t> data);
    void release_dat(hal::ISpiTransport& link) noexcept;

    [[nodiscard]] bool dat_held() const noexcept { return dat_held_; }

    [[nodiscard]] static Ex<void> set_index(ILinkFrame& frame, WideIoIndex index);

    bool active() const noexcept { return bracket_.active(); }

    WideIoIndex index() const noexcept { return bracket_.index(); }

private:
    explicit DownloadSession(FioBracket&& b) noexcept : bracket_(std::move(b)) {}

    FioBracket bracket_;
    bool posted_ = false;
    hal::Width dat_ = hal::Width::Byte;
    bool dat_held_ = false;
};

}
