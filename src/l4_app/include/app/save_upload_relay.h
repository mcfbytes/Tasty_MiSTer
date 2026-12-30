// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "app/round_words.h"
#include "app/save_upload_slot.h"
#include "cores/nvram_save.h"
#include "cores/save_frame.h"
#include "cores/save_servant.h"
#include "cores/save_shape.h"
#include "hal/spi_transport.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/polled.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/park_wake.h"
#include "proto/fio_tenant.h"
#include "proto/save_act.h"
#include "proto/link/wire.h"
#include "proto/link/spi_fio_queue.h"
#include "proto/types.h"
#include "proto/link/upload_session.h"
#include "svc/io_coworker.h"

namespace mister::app {

class SaveUploadRelay final : public proto::IFioTenant, public svc::IIoCoworker {
    TASTY_SEAT_MEDIATOR(RT, Io);

public:
    using Chan = xthread::LoanChannel<SaveUploadSlot, kSaveUploadDepth, SeatTag::RT, SeatTag::Io>;
    using Job = Chan::Job;
    using Loan = Chan::Loan;
    using Ask = SaveUploadSlot::Ask;

    static constexpr proto::FioWordCount kMaxRoundWords{1u + proto::kSavePieceWords};

    static constexpr proto::FioWordCount kCutWords{2};

    static constexpr infra::Tally kActLivenessRounds{64};

    static constexpr infra::Tally kOpenBoundRounds{1024};

    static constexpr proto::FileSize kMaxLead{proto::kSavePieceBytes};

    explicit SaveUploadRelay(xthread::Polled, std::unique_ptr<cores::ISaveServant> servant) noexcept
        : io_{.servant = std::move(servant)},
          chan_(xthread::Polled{}) {}

    explicit SaveUploadRelay(
        xthread::WakeRef<SeatTag::Io> io_wake,
        std::unique_ptr<cores::ISaveServant> servant
    ) noexcept
        : io_{.servant = std::move(servant)},
          chan_(io_wake) {}

    SaveUploadRelay(const SaveUploadRelay&) = delete;
    SaveUploadRelay& operator=(const SaveUploadRelay&) = delete;

    [[nodiscard]] bool order(
        const cores::mra::NvramSave& image,
        std::string_view rel,
        const cores::SaveShape& shape = {}
    ) noexcept;

    void service_rt(
        proto::link::Wire& wire,
        proto::FioWordCount budget_words,
        bool fio_free
    ) noexcept;

    void forget(proto::link::Wire& wire) noexcept;

    [[nodiscard]] bool window_owed() const noexcept {
        return !rt_.unopened.reached(kOpenBoundRounds) && unwritten_();
    }

    [[nodiscard]] bool settled() const noexcept;

    [[nodiscard]] bool drained() const noexcept;

    [[nodiscard]] proto::FioWordCount take_round_words() noexcept;

    void yield_to_reset(proto::link::Wire& wire) noexcept override;

    void serve() noexcept override;

    [[nodiscard]] bool idle() const noexcept override { return chan_.outbound() == 0; }

    void on(const Ask::Start& a, const RelayStamp& h, Job& job) noexcept;
    void on(const Ask::Resume& a, const RelayStamp& h, Job& job) noexcept;
    void misrouted(const Ask& m, Job& job) noexcept;

    void on(const proto::SaveAct::Done& d, Loan& l, proto::link::Wire& wire) noexcept;
    void on(const proto::SaveAct::Open& o, Loan& l, proto::link::Wire& wire) noexcept;
    void on(const proto::SaveAct::Read& r, Loan& l, proto::link::Wire& wire) noexcept;
    void on(const proto::SaveAct::Close& c, Loan& l, proto::link::Wire& wire) noexcept;
    void misrouted(const proto::SaveAct& a, Loan& l, proto::link::Wire& wire) noexcept;

    [[nodiscard]] std::uint32_t started() const noexcept { return rt_.started.get(); }

    [[nodiscard]] std::uint32_t acts() const noexcept { return rt_.acts.get(); }

    [[nodiscard]] std::uint32_t saved() const noexcept { return rt_.saved.get(); }

    [[nodiscard]] std::uint32_t failed() const noexcept { return rt_.failed.get(); }

    [[nodiscard]] std::uint32_t refused() const noexcept { return rt_.refused.get(); }

    [[nodiscard]] std::uint32_t stale() const noexcept { return rt_.stale.get(); }

    [[nodiscard]] std::uint32_t wire_faults() const noexcept { return rt_.wire_faults.get(); }

    [[nodiscard]] std::uint32_t liveness_drops() const noexcept { return rt_.liveness_drops.get(); }

    [[nodiscard]] infra::Tally lost() const noexcept { return infra::Tally{rt_.lost.get()}; }

    [[nodiscard]] Chan::Census census() const noexcept { return chan_.census(); }

private:
    friend struct SaveUploadRelayTestAccess;

    struct Order {
        cores::mra::NvramSave image{};
        FixedStr<kConfigRelCap, StrFit::Reject> rel{};

        cores::SaveFrame frame{};
        std::array<std::uint8_t, proto::kSavePieceBytes> lead{};
        bool owed = false;
    };

    void land_(proto::link::Wire& wire, Loan&& l) noexcept;

    void resume_(Loan& l) noexcept;

    void refuse_(proto::link::Wire& wire) noexcept;
    void fault_(proto::link::Wire& wire) noexcept;
    void start_(hal::Width width) noexcept;

    [[nodiscard]] bool unwritten_() const noexcept {
        return rt_.order.owed || (rt_.pull_out && !rt_.closed);
    }

    void count_loss_() noexcept;

    void leave_() noexcept;

    void stale_(const Loan& l) noexcept;

    void cut_(proto::link::Wire& wire) noexcept;
    void end_pull_(proto::link::Wire& wire) noexcept;
    void close_window_(proto::link::Wire& wire) noexcept;

    [[nodiscard]] RelayStamp head_() const noexcept { return rt_.stamp; }

    struct Rt {
        RelayStamp stamp{CoreGen{1}, ActEpoch{1}};
        bool pull_out = false;
        hal::Width width = hal::Width::Byte;
        std::optional<proto::link::UploadSession> open{};
        Order order{};
        RoundWords round_words{};
        infra::Tally unanswered{};
        infra::Tally unopened{};
        bool closed = false;
        std::optional<RelayStamp> left{};
        xthread::Counter started{}, acts{}, saved{}, failed{}, refused{}, stale{}, wire_faults{},
            liveness_drops{}, lost{};
    };

    struct Io {
        std::unique_ptr<cores::ISaveServant> servant{};
        RelayStamp serving{};
    };

    Rt rt_{};
    Io io_{};
    Chan chan_;
};

}
