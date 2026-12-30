// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/conf_str_cell.h"
#include "app/event.h"
#include "app/manifest_cell.h"
#include "app/mgl.h"
#include "app/mgl_options.h"
#include "app/mgl_outcome.h"
#include "app/mgl_player.h"
#include "app/mra_facts.h"
#include "app/name_config.h"
#include "app/path_text.h"
#include "app/types.h"
#include "infra/tally.h"
#include "infra/xthread/coworker.h"
#include "infra/xthread/diag_log.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "os/clock.h"
#include "svc/vfs.h"

namespace mister::app {

class InfoSink;
class IdentityLatch;

struct MglPumpWiring {
    LinkTxChannel<SeatTag::Ui>& link_tx;
    UiRequestRing& asks;
    const IdentityLatch& identity;
    const ConfStrCell& conf;
    const ManifestCell& manifest;
    NameConfig& names;
    xthread::DiagLog& diag;
    infra::OptRef<InfoSink> info{};
};

enum class MglRemember : std::uint8_t { AsStock, Never };

inline constexpr std::size_t kMglDocMax = 64u * 1024u;

struct MglPumpStats {
    infra::Tally routed{};
    infra::Tally superseded{};
    infra::Tally read_failures{};
    infra::Tally no_rbf{};
    infra::Tally loads{};
    infra::Tally load_retries{};
    infra::Tally armed{};
    infra::Tally abandoned{};
    infra::Tally arm_timeouts{};

    infra::Tally file_items{};
    infra::Tally publishes{};

    infra::Tally item_drops{};

    infra::Tally homes_unbound{};

    infra::Tally busy_replays{};

    infra::Tally paths_remembered{};
    infra::Tally remember_failures{};
};

using MglPumpCell = xthread::Telemetry<MglPumpStats, SeatTag::Ui>;

class MglPump : public xthread::ICoworker {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class State : std::uint8_t { Idle, PendingRead, AwaitingCore, Playing };

    using Wiring = MglPumpWiring;

    MglPump(const svc::Vfs& vfs, const os::IClock& clock, Wiring wiring) noexcept;

    MglPump(const MglPump&) = delete;
    MglPump& operator=(const MglPump&) = delete;

    void set_remember(MglRemember r) noexcept { remember_ = r; }

    void set_info(infra::OptRef<InfoSink> info) noexcept { info_ = info; }

    [[nodiscard]] MglRemember remember() const noexcept { return remember_; }

    [[nodiscard]] bool take_playlist(std::string_view path) noexcept;

    [[nodiscard]] bool take_parsed(const Mgl& doc) noexcept;

    void withdraw() noexcept;

    void serve() noexcept override;

    void on_core_loaded(CorrelationTag tag, bool mgl_capable);
    void on_session_over(CorrelationTag tag);
    void on_request_refused(CorrelationTag tag, Errc why);

    void on_request_done(CorrelationTag tag) noexcept;
    void on_item_failed(CorrelationTag tag, Errc why) noexcept;

    void on_load_waits() noexcept;

    [[nodiscard]] MglTicket ticket() const noexcept { return outcomes_.newest(); }

    [[nodiscard]] MglOutcome outcome(MglTicket ticket) const noexcept {
        return outcomes_.of(ticket);
    }

    using Stats = MglPumpStats;

    [[nodiscard]] Stats stats() const noexcept { return cell_.sample().value; }

    [[nodiscard]] const MglPumpCell& stats_cell() const noexcept { return cell_; }

    [[nodiscard]] State state() const noexcept { return state_; }

    [[nodiscard]] bool unfinished() const noexcept;

    [[nodiscard]] InfoId last_info() const noexcept { return last_info_; }

    [[nodiscard]] std::optional<Errc> last_error() const noexcept { return last_error_; }

    [[nodiscard]] const MglPlayer& player() const noexcept { return player_; }

    [[nodiscard]] CorrelationTag load_tag() const noexcept { return load_tag_; }

    [[nodiscard]] std::string_view resolved_rbf() const noexcept { return rbf_.view(); }

    static constexpr std::chrono::milliseconds kArmTimeoutMs{10000};
    static constexpr std::chrono::milliseconds kLoadRetryMs{2000};

    static constexpr unsigned kMaxLoadRetries = 1;

    static constexpr unsigned kAdvanceCap = 4;

    static constexpr std::chrono::milliseconds kBusyBoundMs{60000};

    static constexpr std::chrono::milliseconds kAnswerBoundMs{10000};

    static constexpr std::chrono::milliseconds kAnswerTailMs{500};

    static constexpr std::chrono::milliseconds kOptionNoticeMs{5000};

    [[nodiscard]] std::string_view rbf_request() const noexcept { return want_.view(); }

private:
    void enter(State s) noexcept;
    void check_invariant() const noexcept;

    void begin_read();

    [[nodiscard]] bool resolve_and_load(std::string_view want);
    void pump_advance();

    [[nodiscard]] bool reset_waits_() noexcept;
    void abandon(InfoId id, Errc code);

    void fail_read_(Errc code) noexcept;

    bool publish_load();

    [[nodiscard]] Ex<void> resolve_rbf(std::string_view want);

    void bind_homes();

    void bind_games_paths_();

    void mount_manifest_(bool mgl_capable);

    void check_options_(CoreScope scope);

    void replay_busy_(CorrelationTag tag);

    [[nodiscard]] CoreScope sample_scope();

    void settle_if_played_() noexcept;
    void drop_answer_() noexcept;

    void latch_remember_();

    const svc::Vfs& vfs_;
    const IdentityLatch& identity_;
    const ConfStrCell& conf_cell_;
    const ManifestCell& manifest_;
    NameConfig& names_;
    MglRemember remember_ = MglRemember::AsStock;

    ConfStrText conf_scratch_{};
    const os::IClock& clock_;
    infra::OptRef<InfoSink> info_{};
    UiRequestRing& asks_;
    xthread::DiagLog& diag_;

    MglPlayer player_;
    State state_ = State::Idle;
    bool playing_manifest_ = false;
    Stats stats_{};

    MglPumpCell cell_{};

    struct PublishOnExit {
        MglPump* self;

        ~PublishOnExit() { self->cell_.publish(self->stats_); }
    };

    MglOutcomes outcomes_{};
    os::Deadline answer_due_ = os::Deadline::immediate();
    CorrelationTag last_answered_{};
    std::optional<os::Deadline> reset_bound_{};
    std::optional<Errc> item_error_{};
    InfoId last_info_ = InfoId::None;

    std::optional<Errc> last_error_{};

    bool pending_ = false;

    FixedStr<kPathMax, StrFit::Clip> latch_{};

    FixedStr<kPathMax, StrFit::Clip> want_{};
    FixedStr<kPathMax, StrFit::Clip> rbf_{};

    MglOptionList options_{};
    MglFolder folder_{};
    MglOptionsId options_id_{};
    MglOptionsId last_options_id_{};
    bool options_dropped_ = false;
    std::optional<os::Deadline> option_notice_{};

    infra::ByteCount doc_len_{};
    char doc_[kMglDocMax]{};

    std::optional<Mgl> latched_doc_{};
    std::optional<Mgl> armed_doc_{};

    std::optional<MraFacts> mgl_facts_{};

    CorrelationTag load_tag_{};

    std::uint32_t retries_used_ = 0;

    bool overtaken_ = false;

    os::Deadline arm_deadline_ = os::Deadline::immediate();
    os::Deadline retry_deadline_ = os::Deadline::immediate();

    std::optional<os::Deadline> busy_since_{};
};

}
