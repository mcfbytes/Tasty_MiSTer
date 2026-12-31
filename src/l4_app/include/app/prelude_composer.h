// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "app/audio_pump.h"
#include "app/prelude_stats.h"
#include "app/staged_frame.h"
#include "app/video_stager.h"
#include "hal/output_decl.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/span_cut.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "os/raw_monotonic_clock.h"
#include "proto/link_event.h"
#include "proto/types.h"
#include "svc/filter_format.h"
#include "svc/filter_send_plan.h"
#include "svc/types.h"
#include "svc/video/filter_set.h"
#include "svc/video/video_sample.h"

namespace mister::app {

class PreludeComposer {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        const os::IClock& clock;
        PreludeStatsCell& stats_cell;

        hal::OutputKind output = hal::OutputKind::Negotiated;

        bool sends_filters = true;
    };

    struct Answers {
        PreludeCompletions completions{};
        proto::ReplyWord hdmi_int{};
    };

    struct Inputs {
        ArCustomWords ar_custom{};
        svc::video::ShadowMaskWord shadow{};

        std::string_view core{};
        std::string_view afilter_default{};
    };

    enum class ModeEdge : std::uint8_t { None, Emitted };

    static constexpr std::chrono::milliseconds kReplyDeadline{1000};

    explicit PreludeComposer(Wiring w) noexcept : w_(std::move(w)) {}

    PreludeComposer(const PreludeComposer&) = delete;
    PreludeComposer& operator=(const PreludeComposer&) = delete;

    void arm(bool front_end, VideoStager& wire) noexcept;

    void begin(const Inputs& in, AudioPump& audio) noexcept;

    void take_filters(std::unique_ptr<svc::video::FilterSet> set) noexcept;

    [[nodiscard]] Ex<void> publish(
        proto::UioOp op,
        std::span<const hal::LinkWord> w,
        VideoStager& wire
    );

    void on_reply(
        const proto::LinkEvent::FrameReply& r,
        VideoStager& wire,
        AudioPump& audio
    ) noexcept;

    [[nodiscard]] bool owns(proto::StageGen gen) const noexcept;

    void service(VideoStager& wire, AudioPump& audio) noexcept;

    void abandon() noexcept;

    [[nodiscard]] bool holding_mode() const noexcept;

    [[nodiscard]] ModeEdge mode_edge() const noexcept { return mode_edge_; }

    void owe_scaling_pair() noexcept { pair_owed_ = true; }

    [[nodiscard]] std::optional<svc::ScalerCaps> scaler_caps() const noexcept { return caps_; }

    [[nodiscard]] Answers answers() const noexcept { return answers_; }

    [[nodiscard]] bool idle() const noexcept;

    [[nodiscard]] proto::ReplyWord gamma_cap() const noexcept { return gamma_cap_; }

    [[nodiscard]] proto::ReplyWord shadow_cap() const noexcept { return shadow_cap_; }

    [[nodiscard]] bool restream(
        std::unique_ptr<svc::video::FilterSet> set,
        VideoStager& wire
    ) noexcept;

    [[nodiscard]] const PreludeStatsCell& stats_cell() const noexcept { return w_.stats_cell; }

private:
    struct Publish {
        std::span<const hal::LinkWord> v{};

        [[nodiscard]] bool fits_block() const noexcept {
            return !v.empty() && v.size() <= VideoStager::kWords;
        }

        [[nodiscard]] FrameWordCount count() const noexcept {
            const std::uint8_t words = static_cast<std::uint8_t>(v.size());
            return FrameWordCount{words};
        }

        [[nodiscard]] std::uint32_t detail() const noexcept {
            const std::uint32_t words = static_cast<std::uint32_t>(v.size());
            return words;
        }

        [[nodiscard]] std::span<const hal::LinkWord> words() const noexcept { return v; }
    };

    struct RepliesOwed {
        std::uint8_t v = 0;

        [[nodiscard]] constexpr bool is_set() const noexcept { return v != 0; }

        constexpr void settle_one() noexcept {
            if (v != 0)
                --v;
        }

        friend constexpr bool operator==(RepliesOwed, RepliesOwed) = default;
    };

    struct HeldCount {
        std::size_t v = 0;

        constexpr void add_one() noexcept { ++v; }

        [[nodiscard]] constexpr infra::Tally stats_word() const noexcept {
            return infra::Tally{static_cast<std::uint32_t>(v)};
        }

        friend constexpr bool operator==(HeldCount, HeldCount) = default;
    };

    struct ChunkWords {
        std::size_t v = 0;

        [[nodiscard]] FrameWordCount frame_words() const noexcept {
            const std::uint8_t words = static_cast<std::uint8_t>(v);
            return FrameWordCount{words};
        }

        [[nodiscard]] infra::Tally stats_word() const noexcept {
            return infra::Tally{static_cast<std::uint32_t>(v)};
        }

        [[nodiscard]] svc::FilterBankWordIndex past(svc::FilterBankWordIndex from) const noexcept {
            const std::size_t place = from.wire_offset(svc::FilterAddressGrid{});
            return svc::FilterBankWordIndex{place + v};
        }

        template <class WordAt>
        void fill(
            std::span<hal::LinkWord> block,
            svc::FilterBankWordIndex from,
            WordAt&& word_at
        ) const {
            const std::size_t base = from.wire_offset(svc::FilterAddressGrid{});
            for (std::size_t i = 0; i < v; ++i)
                block[i] = hal::LinkWord{word_at(svc::FilterBankWordIndex{base + i})};
        }

        friend constexpr bool operator==(ChunkWords, ChunkWords) = default;
    };

    struct FilterReply {
        std::uint16_t v = 0;

        [[nodiscard]] static FilterReply of(proto::ReplyWord word) noexcept {
            const std::uint16_t bits = word.v;
            return FilterReply{bits};
        }

        [[nodiscard]] svc::FltFlags flags() const noexcept {
            const std::uint16_t bits = v;
            return svc::FltFlags{bits};
        }
    };

    static constexpr RepliesOwed kFbufProbesReplies{3};

    static constexpr RepliesOwed kFbufProbeReplies{1};

    struct Held {
        proto::UioOp op{};
        FrameWordCount n{};
        std::array<hal::LinkWord, VideoStager::kWords> w{};
        bool live = false;

        [[nodiscard]] std::span<const hal::LinkWord> words() const noexcept {
            return infra::affine::first(std::span<const hal::LinkWord>(w), n);
        }
    };

    struct InFlight {
        proto::StageGen gen{};
        StagedFrame::Kind kind{};
        RepliesOwed remaining{};
    };
    enum class Release : std::uint8_t { None, ModeInBlock, ShadowMask, AudioTail, Modes, Settle };

    [[nodiscard]] os::RawMonotonicClock::time_point now() const noexcept { return w_.clock.now(); }

    [[nodiscard]] Ex<void> stage_(
        const StagedFrame& f,
        StagedFrame::Kind kind,
        RepliesOwed replies,
        VideoStager& wire
    ) noexcept;
    [[nodiscard]] InFlight* find_flight_(proto::StageGen gen) noexcept;
    [[nodiscard]] Held* find_held_(proto::UioOp op) noexcept;
    [[nodiscard]] const Held* find_held_(proto::UioOp op) const noexcept;
    [[nodiscard]] HeldCount held_count_() const noexcept;
    void hold_(proto::UioOp op, Publish words) noexcept;

    void release_held_(proto::UioOp op) noexcept;

    void note_mode_staged_(const VideoStager& wire) noexcept;
    void publish_stats_() noexcept;
    void release_step_(VideoStager& wire, const AudioPump& audio) noexcept;
    void begin_release_(VideoStager& wire, const AudioPump& audio) noexcept;
    void finish_block_(VideoStager& wire, const AudioPump& audio) noexcept;
    void service_stream_(VideoStager& wire, const AudioPump& audio) noexcept;
    void service_wheel_(VideoStager& wire) noexcept;

    void open_composition_(const svc::video::VideoSample& s) noexcept;
    void on_fltnum_(
        const proto::LinkEvent::FrameReply& r,
        VideoStager& wire,
        const AudioPump& audio
    ) noexcept;
    void on_restream_reply_(const proto::LinkEvent::FrameReply& r) noexcept;

    void expire_restream_() noexcept;

    Wiring w_;
    PreludeStep step_ = PreludeStep::Idle;
    bool bound_ok_ = false;
    proto::BindGeneration bound_{};
    bool front_end_ = false;
    bool began_ = false;
    bool fbuf_owed_ = false;
    bool filter_owed_ = false;
    Inputs inputs_{};
    std::unique_ptr<svc::video::FilterSet> set_{};

    svc::FilterSendPlan plan_{};
    svc::FilterFormat fmt_{};
    svc::video::VFilter vert_ = svc::video::VFilter::Horz;
    bool bare_ = false;
    bool bare_no_digests_ = false;
    svc::FilterSendPlan::SegIndex seg_{};
    svc::FilterBankWordIndex cursor_{};
    svc::video::FilterBank sent_h_{};
    svc::video::FilterBank sent_v_{};

    ResendSeq last_filter_seq_{};
    ResendSeq last_scaling_seq_{};
    bool wheel_active_ = false;
    bool pair_owed_ = false;

    proto::StageGen restream_gen_{};
    bool restream_await_ = false;
    std::optional<os::Deadline> restream_deadline_{};
    bool restream_owed_ = false;
    svc::FltFlags restream_flags_{};

    proto::ReplyWord gamma_cap_{};
    proto::ReplyWord shadow_cap_{};

    std::array<Held, 8> held_{};
    std::array<InFlight, VideoStager::kFramesInFlight> flight_{};

    Release release_ = Release::None;

    proto::StageGen mode_gen_{};
    ModeEdge mode_edge_ = ModeEdge::None;
    std::optional<svc::ScalerCaps> caps_{};
    bool mode_in_block_done_ = false;
    bool shadow_done_ = false;
    bool tail_done_ = false;
    std::optional<os::Deadline> deadline_{};

    Answers answers_{};
    PreludeStats stats_{};
};

}
