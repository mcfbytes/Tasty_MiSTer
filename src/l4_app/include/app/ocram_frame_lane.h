// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

#include "app/ocram_frame_grant.h"
#include "hal/ocram.h"
#include "hal/ocram_lane_arg.h"
#include "hal/ocram_lframe_stage.h"
#include "hal/ocram_record.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_rt.h"
#include "infra/tally.h"
#include "proto/disk_act.h"
#include "proto/link/capture_frame.h"
#include "proto/link/frame_lane.h"
#include "proto/link/frame_ticket.h"
#include "proto/link_sel.h"
#include "proto/types.h"

namespace mister::app {

class OcramFrameLane final : public proto::link::IFrameLane {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr proto::FioWordCount kBoundSiteWords{64};

    static constexpr proto::FioWordCount kStageFrame = std::max(
        kBoundSiteWords,
        proto::DiskAct::max_wide_words()
    );

    static constexpr hal::ocram::Words kStage = hal::ocram::Words::carrying(kStageFrame);
    static_assert(
        kStage <= hal::ocram::RecordHeader::kMostCaptured,
        "a capture the stage holds is one the player takes"
    );
    static constexpr std::size_t kMaxPlays = 2;

    struct Counts {
        infra::Tally records{};
        infra::Tally posted{};
        infra::Tally refused{};
        infra::Tally abandoned{};
    };

    OcramFrameLane() = default;
    OcramFrameLane(const OcramFrameLane&) = delete;
    OcramFrameLane& operator=(const OcramFrameLane&) = delete;

    [[nodiscard]] bool bind(const OcramFrameGrant& grant) noexcept;

    void unbind() noexcept;

    [[nodiscard]] bool bound() const noexcept { return lend_.lent(); }

    [[nodiscard]] bool holds_writer() const noexcept { return ring_.has_value(); }

    [[nodiscard]] bool suspended() const noexcept { return suspended_; }

    [[nodiscard]] bool posted() const noexcept { return posted_; }

    [[nodiscard]] const Counts& counts() const noexcept { return counts_; }

    using proto::ILinkFrame::begin;
    [[nodiscard]] Ex<void> begin(proto::LinkSel sel, hal::LinkWord op) override;
    [[nodiscard]] Ex<void> word(hal::LinkWord w) override;

    [[nodiscard]] Ex<void> end() override;
    [[nodiscard]] std::optional<hal::LinkWord> opcode_reply() const noexcept override;

    [[nodiscard]] bool ide_frames() const noexcept override;
    [[nodiscard]] bool captures() const noexcept override;
    [[nodiscard]] Ex<void> capture(const proto::link::CaptureFrame& frame) override;

    void settle() noexcept override;
    [[nodiscard]] bool busy() const noexcept override;
    [[nodiscard]] bool drained() const noexcept override;
    [[nodiscard]] bool takes(proto::LinkSel sel, proto::FioWordCount words) const noexcept override;
    [[nodiscard]] bool has_room(
        proto::LinkSel sel,
        proto::FioWordCount words
    ) const noexcept override;
    [[nodiscard]] proto::link::FrameTicket ticket() const noexcept override;
    [[nodiscard]] proto::link::FramePlay play_of(
        proto::link::FrameTicket ticket
    ) const noexcept override;
    void abandon() noexcept override;
    void suspend() noexcept override;
    void resume() noexcept override;

private:
    struct Plays {
        std::array<hal::ocram::LaneArg::Sel, kMaxPlays> sel{};
        std::size_t count = 0;

        void add_served(const hal::ocram::LaneShape& shape, hal::ocram::LaneArg::Sel s) noexcept {
            if (count < sel.size() && shape.serves(s))
                sel[count++] = s;
        }
    };

    struct Cut {
        proto::link::FrameTicket after{};
        proto::link::FrameTicket last{};

        [[nodiscard]] bool holds(proto::link::FrameTicket t) const noexcept {
            return after < t && t <= last;
        }

        void widen(Cut next) noexcept {
            if (last.names_frame())
                next.after = after;
            *this = next;
        }
    };

    [[nodiscard]] Plays plays_(proto::LinkSel sel) const noexcept;

    [[nodiscard]] hal::ocram::Words extent_(
        proto::LinkSel sel,
        proto::FioWordCount words
    ) const noexcept;

    [[nodiscard]] hal::ocram::RecordHeader header_(hal::ocram::LaneArg::Sel sel) const noexcept;

    [[nodiscard]] bool publish_() noexcept;
    void redeem_() noexcept;
    void drop_posted_() noexcept;

    hal::ocram::RingLend lend_{};
    std::optional<hal::ocram::LaneShape> shape_{};
    bool captures_ = false;
    bool ide_frames_ = false;
    std::optional<hal::ocram::RingWriter<seat_owner::RT>> ring_{};
    hal::ocram::LFrameStage<kStage> stage_{};
    std::optional<hal::ocram::LaneArg::Tag> tag_{};
    proto::LinkSel sel_ = proto::LinkSel::Io;
    bool open_ = false;
    bool posted_ = false;
    bool unplayed_ = false;
    bool drained_ = true;
    bool suspended_ = false;
    proto::link::FrameTicket issued_{};
    proto::link::FrameTicket resolved_{};
    Cut cut_{};
    Counts counts_{};
};

}
