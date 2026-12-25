// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/ocram.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "proto/capture_tag.h"
#include "proto/disk_act.h"
#include "proto/link/capture_frame.h"
#include "proto/link/capture_tally.h"
#include "proto/link/reply_source.h"

namespace mister::app {

class OcramReplyReader final : public proto::link::IReplySource {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit OcramReplyReader(const hal::ocram::RingLend& evt) noexcept : lend_(evt) {}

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
    using Reader = hal::ocram::RingReader<seat_owner::Io>;

    static constexpr hal::ocram::Words kMostReply = hal::ocram::Words::carrying(
        proto::DiskAct::max_capture_words()
    );
    static_assert(kMostReply <= hal::ocram::RecordHeader::kMostCaptured);

    [[nodiscard]] bool keep_(
        const Reader::Record& rec,
        const proto::link::CaptureFrame& asked,
        std::span<std::byte> into
    ) noexcept;

    hal::ocram::RingLend lend_;
    std::optional<Reader> evt_{};
    proto::CaptureTag last_{};
    proto::link::CaptureTally tally_{};
    std::array<std::uint32_t, kMostReply.size()> reply_{};
};

}
