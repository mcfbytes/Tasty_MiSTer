// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "app/evt_pump.h"
#include "app/evt_taker.h"
#include "hal/ocram.h"
#include "infra/seat.h"
#include "proto/capture_tag.h"
#include "proto/disk_act.h"
#include "proto/link/capture_frame.h"
#include "proto/link/capture_tally.h"
#include "proto/link/reply_source.h"

namespace mister::app {

class OcramReplyReader final : public proto::link::IReplySource, private IEvtTaker {
    TASTY_SEAT_RESIDENT(Io);

public:
    OcramReplyReader(EvtPump& pump, const hal::ocram::RingLend& evt) noexcept
        : pump_(pump),
          lend_(evt) {}

    OcramReplyReader(const OcramReplyReader&) = delete;
    OcramReplyReader& operator=(const OcramReplyReader&) = delete;

    [[nodiscard]] std::optional<proto::CaptureTag> open() noexcept override;
    [[nodiscard]] bool take(
        const proto::link::CaptureFrame& asked,
        std::span<std::byte> into
    ) noexcept override;

    [[nodiscard]] const proto::link::CaptureTally& tally() const noexcept override {
        TASTY_SEAT_BODY(OcramReplyReader);
        return tally_;
    }

private:
    static constexpr hal::ocram::Words kMostReply = hal::ocram::Words::carrying(
        proto::DiskAct::max_capture_words()
    );
    static_assert(kMostReply <= hal::ocram::RecordHeader::kMostCaptured);

    struct Wanted {
        proto::link::CaptureFrame asked;
        std::span<std::byte> into;
    };

    [[nodiscard]] EvtTake take_record(
        const EvtRecord& rec,
        const EvtReader& ring
    ) noexcept override;

    [[nodiscard]] bool keep_(
        const EvtRecord& rec,
        const EvtReader& ring,
        const Wanted& wanted
    ) noexcept;

    EvtPump& pump_;
    hal::ocram::RingLend lend_;
    std::optional<Wanted> wanted_{};
    bool matched_ = false;
    bool whole_ = false;
    proto::CaptureTag last_{};
    proto::link::CaptureTally tally_{};
    std::array<std::uint32_t, kMostReply.size()> reply_{};
};

}
