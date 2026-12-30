// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "cores/mac/cd_flush.h"
#include "cores/mac/mac_cd_address.h"
#include "cores/mac/mac_cd_cdb.h"
#include "cores/mac/mac_cd_ports.h"
#include "cores/mac/mac_cd_state.h"
#include "cores/mac/mac_cd_toc.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::cores::mac {

class MacCdTransport {
    TASTY_SEAT_RESIDENT(Io);

public:
    void reset() noexcept;

    void load(const MacCdToc& toc) noexcept;
    void unload() noexcept;
    void halt() noexcept;
    void command(const MacCdCdb& cdb) noexcept;

    [[nodiscard]] std::optional<proto::Lba> next_frame() noexcept;

    [[nodiscard]] MacCdAudio audio() const noexcept { return audio_; }

    [[nodiscard]] MacCdPosition position() const noexcept;

    [[nodiscard]] const MacCdPorts& ports() const noexcept { return ports_; }

    [[nodiscard]] CdFlush flush() const noexcept { return flush_; }

    [[nodiscard]] infra::OptRef<const MacCdToc> toc() const noexcept {
        return toc_ ? infra::OptRef<const MacCdToc>{*toc_} : infra::OptRef<const MacCdToc>{};
    }

    [[nodiscard]] CdAddress head() const noexcept { return head_; }

    [[nodiscard]] CdAddress stop() const noexcept { return stop_; }

private:
    enum class Scan : std::uint8_t { None, Forward, Reverse };

    struct Range {
        CdAddress first{};
        CdAddress after{};
    };

    [[nodiscard]] CdAddress lead_out_() const noexcept;

    [[nodiscard]] Range tracks_(svc::TrackIndex first, svc::TrackIndex after) const noexcept;

    void seek_(CdAddress at) noexcept;

    void keep_stop_ahead_() noexcept;
    void play_(Range range) noexcept;
    void scan_from_(const MacCdCdb& cdb) noexcept;
    void sony_(const MacCdCdb& cdb) noexcept;

    MacCdAudio audio_ = MacCdAudio::Idle;
    Scan scan_ = Scan::None;
    CdAddress head_{};
    CdAddress stop_{};
    CdAddress fetch_{};
    MacCdPorts ports_{};
    CdFlush flush_{};
    std::optional<MacCdToc> toc_;
};

}
