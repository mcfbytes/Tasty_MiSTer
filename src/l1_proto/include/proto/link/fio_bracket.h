// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/seat.h"
#include "infra/prelude.h"
#include "hal/spi_transport.h"
#include "proto/session_params.h"
#include "proto/types.h"

namespace mister::proto::link {

class DownloadSession;

class FioBracket {
    TASTY_SEAT_RESIDENT(RT);

public:
    [[nodiscard]] static Ex<FioBracket> begin(
        hal::ISpiTransport& link,
        WideIoIndex index,
        hal::LinkWord mode,
        const SessionParams& params
    );

    [[nodiscard]] static Ex<FioBracket> window(
        hal::ISpiTransport& link,
        WideIoIndex index,
        hal::LinkWord mode,
        AuxValue address = {}
    );

    [[nodiscard]] static Ex<void> set_index(ILinkFrame& frame, WideIoIndex index);
    [[nodiscard]] static Ex<void> send_file_info(ILinkFrame& frame, std::string_view ext);

    ~FioBracket();

    FioBracket(FioBracket&& o) noexcept : open_(std::exchange(o.open_, false)), index_(o.index_) {}

    FioBracket& operator=(FioBracket&&) = delete;

    [[nodiscard]] Ex<void> end(hal::ISpiTransport& link);

    [[nodiscard]] Ex<bool> end_or_post(hal::ISpiTransport& link);

    [[nodiscard]] static Ex<bool> close_late(hal::ISpiTransport& link);

    [[nodiscard]] bool active() const noexcept { return open_; }

    [[nodiscard]] WideIoIndex index() const noexcept { return index_; }

private:
    friend class DownloadSession;

    void detach() noexcept { open_ = false; }

    explicit FioBracket(WideIoIndex index) noexcept : index_(index) {}

    bool open_ = true;
    WideIoIndex index_;
};

}
