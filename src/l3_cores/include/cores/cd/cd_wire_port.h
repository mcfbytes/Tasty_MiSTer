// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include "cores/cd/cd_command_words.h"
#include "cores/cd/cd_profile.h"
#include "cores/cd/cd_sector_act.h"
#include "cores/cd/cdwire.h"
#include "cores/core_profile.h"
#include "hal/spi_transport.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/image_sink.h"
#include "proto/session_params.h"
#include "proto/link/wire.h"

namespace mister::cores::cd {

class CdEngine;

class CdWirePort {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit CdWirePort(const CdProfile& cd);
    ~CdWirePort();
    CdWirePort(const CdWirePort&) = delete;
    CdWirePort& operator=(const CdWirePort&) = delete;

    [[nodiscard]] Ex<void> send_data(
        proto::link::Wire& wire,
        IoIndex io_index,
        std::span<const std::byte> payload,
        proto::IImageSink& sink
    );
    [[nodiscard]] Ex<void> bracket_inline(
        proto::link::Wire& wire,
        IoIndex io_index,
        std::span<const std::byte> payload,
        proto::IImageSink& sink,
        const proto::SessionParams& params = {}
    );

    [[nodiscard]] Ex<void> send_status(
        proto::link::Wire& wire,
        std::span<const hal::LinkWord> words
    );
    bool can_send_data(hal::ISpiTransport& link, cdwire::Selector selector);
    [[nodiscard]] bool egress_idle(const proto::link::Wire& wire) const noexcept;
    [[nodiscard]] Ex<void> submit_sector(proto::link::Wire& wire, const CdSectorAct& act);

    [[nodiscard]] std::optional<CdCommandWords> read_command_edge(
        hal::ISpiTransport& link,
        CdEngine& eng
    ) noexcept;

    void count_fault() noexcept { wire_faults_.add(); }

    [[nodiscard]] infra::Tally wire_faults() const noexcept { return wire_faults_; }

    [[nodiscard]] bool cdda_capture_armed() const noexcept { return cdda_cap_ != nullptr; }

private:
    struct CddaCapture;
    std::unique_ptr<CddaCapture> cdda_cap_;

    const CdProfile& cd_;
    infra::Tally wire_faults_{};
};

}
