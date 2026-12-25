// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "app/log_lane.h"
#include "app/log_rec.h"
#include "infra/decimal_text.h"
#include "infra/message_sum.h"
#include "infra/narrow_duration.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/service_slot.h"
#include "infra/tally.h"
#include "infra/xthread/diag_log.h"
#include "log_line.h"
#include "proto/types.h"

namespace mister::fw {

class LogLaneDrain {
    TASTY_SEAT_RESIDENT(Diag);

public:
    LogLaneDrain(
        xthread::DiagLog& diag,
        app::LogLane& rt_lane,
        infra::OptRef<app::MainLogLane> main_lane
    ) noexcept;

    LogLaneDrain(const LogLaneDrain&) = delete;
    LogLaneDrain& operator=(const LogLaneDrain&) = delete;

    void drain() noexcept;

    [[nodiscard]] app::LogLane& rt_lane() noexcept { return lane_rt_; }

    [[nodiscard]] infra::Tally misroutes() const noexcept { return misrouted_; }

    void on(const app::LogRec::DeadlineMiss& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::SessionTransition& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::StagingRung& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::CoreLoad& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::CoreUnload& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::Mount& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::Unmount& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::Refusal& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::RingLoss& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::DoorbellBound& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::DoorbellPolling& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::PhaseTolerated& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::ConfStrArrived& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::ProgramFailed& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::ProgramImage& a, const app::LogRec::Head& h) noexcept;
    void on(const app::LogRec::LoadRefused& a, const app::LogRec::Head& h) noexcept;
    void misrouted(const app::LogRec& r) noexcept;

private:
    void render(const app::LogRec& r) noexcept;
    void line_(
        app::LogRec::Kind k,
        const app::LogRec::Head& h,
        std::uint32_t a,
        std::uint32_t b
    ) noexcept;
    void line_(app::LogRec::Kind k, const app::LogRec::Head& h, const LogWords& w) noexcept;
    void line_(
        app::LogRec::Kind k,
        const app::LogRec::Head& h,
        infra::Nanos32 a,
        ServiceSlot slot
    ) noexcept;
    void line_(app::LogRec::Kind k, const app::LogRec::Head& h, proto::SlotIndex slot) noexcept;

    using LossCounts = std::array<std::uint32_t, infra::ordinal(app::LogRec::Kind::kCount)>;

    using LossMoves = std::
        array<std::optional<std::uint32_t>, infra::ordinal(app::LogRec::Kind::kCount)>;

    struct LossWatch {
        TASTY_SEAT_RESIDENT(Diag);

        LossCounts last{};

        [[nodiscard]] LossMoves moved(const LossCounts& losses) noexcept {
            LossMoves out{};
            for (std::size_t k = 0; k < last.size(); ++k) {
                if (losses[k] == last[k])
                    continue;
                last[k] = losses[k];
                out[k] = losses[k];
            }
            return out;
        }
    };

    enum class LogLaneId : std::uint8_t { Rt, Main };

    [[nodiscard]] static constexpr const char* name(LogLaneId l) noexcept {
        switch (l) {
            case LogLaneId::Rt:
                return "log";
            case LogLaneId::Main:
                return "log_main";
        }
        std::unreachable();
    }

    template <class Lane>
    void drain_lane_(
        Lane& lane,
        typename Lane::Consumer& rx,
        LossWatch& watch,
        LogLaneId id
    ) noexcept;
    void voice_losses_(const LossMoves& moved, LogLaneId lane) noexcept;

    struct MissWindow {
        TASTY_SEAT_RESIDENT(Diag);

        static constexpr std::chrono::nanoseconds kSpan = std::chrono::minutes{1};
        static constexpr infra::Tally kMostLines{16};
        enum class Line : std::uint8_t { Print, FirstHeld, Held };

        std::optional<std::chrono::nanoseconds> opened{};
        infra::Tally printed{};
        infra::Tally held{};
        bool told = false;

        [[nodiscard]] Line look(std::chrono::nanoseconds at) noexcept;
    };

    xthread::DiagLog& diag_;
    app::LogLane& lane_rt_;
    app::LogLane::Consumer rt_rx_;
    LossWatch rt_watch_{};
    infra::OptRef<app::MainLogLane> lane_main_{};
    app::MainLogLane::Consumer main_rx_;
    LossWatch main_watch_{};
    MissWindow misses_{};
    infra::Tally misrouted_{};
    infra::Tally voiced_misrouted_{};
};

}
