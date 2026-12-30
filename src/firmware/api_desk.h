// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <variant>

#include "app/api/api_answer.h"
#include "app/api/api_ask.h"
#include "app/api/api_notice.h"
#include "app/api/api_reason.h"
#include "app/api/api_session.h"
#include "app/api/api_slot.h"
#include "app/audio_pump.h"
#include "app/audio_lend.h"
#include "app/conf_str_cell.h"
#include "app/event.h"
#include "app/mgl_ticket.h"
#include "app/notice_list.h"
#include "app/notice.h"
#include "app/notice_echo.h"
#include "app/replay_status.h"
#include "app/shot_ticket.h"
#include "app/types.h"
#include "app/ui_request_ring.h"
#include "infra/error.h"
#include "infra/fixed_ring.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/ordinal_rows.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/coworker.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/types.h"

namespace mister::app {
class IdentityLatch;
class MglPump;
class ScreenshotPump;
}

namespace mister::ui {
class MenuModel;
struct PageContext;
}

namespace mister::fw {

class ApiDesk final : public xthread::ICoworker, public app::INoticeEcho {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        app::api::ApiChannel& channel;
        app::api::ApiNoticeLane& notices;
        xthread::WakeRef<SeatTag::Api> api_wake;
        app::api::ApiSessionCell& session;
        const app::IdentityLatch& identity;
        const app::ConfStrCell& conf_str;
        app::UiRequestRing& asks;
        app::MglPump& mgl;
        app::AudioLend audio;
        ui::MenuModel& menu;
        ui::PageContext& ctx;
        const os::IClock& clock;
    };

    explicit ApiDesk(const Wiring& w) noexcept;

    void lend(app::ScreenshotPump& shots, const app::ReplayStatusCell& replay) noexcept;

    void set_enabled(bool on) noexcept { enabled_ = on; }

    void serve() noexcept override;

    void on_pause() noexcept override;

    void on_stop() noexcept override;

    void on_core_loaded(proto::CorrelationTag tag) noexcept;

    void on_session_over(proto::CorrelationTag tag) noexcept;
    void on_request_done(proto::CorrelationTag tag) noexcept;
    void on_request_refused(proto::CorrelationTag tag, Errc why) noexcept;
    void on_mount_refused(
        proto::CorrelationTag tag,
        const app::Event::MountRefused& refused
    ) noexcept;
    void on_advisory(Errc why) noexcept;
    void on_info(proto::CorrelationTag tag, app::InfoId id) noexcept;

    void notice_info(app::InfoId id) noexcept override;

    using Ask = app::api::ApiAsk;
    using Answer = app::api::ApiAnswer;

    class Wait final {
    public:
        struct OnEvent {
            proto::CorrelationTag tag;
            bool on_core;
        };

        struct OnPlaylist {
            app::MglTicket ticket;
        };

        struct OnShot {
            app::ShotTicket ticket;
        };

        struct OnMenu {};
        enum class Kind : std::uint8_t { Event, Playlist, Shot, Menu, kCount };
        using Arm = std::variant<OnEvent, OnPlaylist, OnShot, OnMenu>;
        static_assert(
            std::variant_size_v<Arm> == infra::ordinal(Kind::kCount),
            "ApiDesk::Wait: one Kind per arm"
        );
        template <Kind K, class T>
        static constexpr bool
            kArmIs = std::is_same_v<std::variant_alternative_t<infra::ordinal(K), Arm>, T>;
        static_assert(
            kArmIs<Kind::Event, OnEvent>
            && kArmIs<Kind::Playlist, OnPlaylist>
            && kArmIs<Kind::Shot, OnShot>
            && kArmIs<Kind::Menu, OnMenu>
        );

        constexpr Wait() noexcept = default;

        template <class T>
            requires(
                std::is_same_v<T, OnEvent>
                || std::is_same_v<T, OnPlaylist>
                || std::is_same_v<T, OnShot>
                || std::is_same_v<T, OnMenu>
            )
        constexpr explicit Wait(const T& arm) noexcept : arm_(arm) {}

        [[nodiscard]] constexpr Kind kind() const noexcept {
            return static_cast<Kind>(arm_.index());
        }

        template <class T>
        [[nodiscard]] constexpr infra::OptRef<const T> as() const noexcept {
            return infra::opt_ref_of(std::get_if<T>(&arm_));
        }

    private:
        Arm arm_{};
    };

    struct WaitRow {
        Wait::Kind kind;
        std::chrono::milliseconds patience;
        app::api::ApiReason expired;
    };

    struct Taken {
        std::optional<Answer> answer{};
        Wait wait{};
    };

    using Result = Taken;
    [[nodiscard]] Taken on(const Ask::LoadCore& a) noexcept;
    [[nodiscard]] Taken on(const Ask::Launch& a) noexcept;
    [[nodiscard]] Taken on(const Ask::Reset& a) noexcept;
    [[nodiscard]] Taken on(const Ask::LoadFile& a) noexcept;
    [[nodiscard]] Taken on(const Ask::Mount& a) noexcept;
    [[nodiscard]] Taken on(const Ask::Unmount& a) noexcept;
    [[nodiscard]] Taken on(const Ask::OpenMenu& a) noexcept;
    [[nodiscard]] Taken on(const Ask::CloseMenu& a) noexcept;
    [[nodiscard]] Taken on(const Ask::Screenshot& a) noexcept;
    [[nodiscard]] Taken on(const Ask::SetVolume& a) noexcept;
    [[nodiscard]] Taken on(const Ask::MuteAudio& a) noexcept;
    [[nodiscard]] Taken misrouted(const Ask& ask) noexcept;

    [[nodiscard]] infra::Tally acts() const noexcept { return acts_; }

    [[nodiscard]] infra::Tally timeouts() const noexcept { return timeouts_; }

    static constexpr infra::Tally kNewActs{2};
    static constexpr std::chrono::milliseconds kPatience{75'000};

    static constexpr std::chrono::milliseconds kMenuPatience{2'000};
    static constexpr std::array<WaitRow, infra::ordinal(Wait::Kind::kCount)> kWaitRows{{
        {Wait::Kind::Event, kPatience, app::api::ApiReason::Timeout},
        {Wait::Kind::Playlist, kPatience, app::api::ApiReason::Timeout},
        {Wait::Kind::Shot, kPatience, app::api::ApiReason::Timeout},
        {Wait::Kind::Menu, kMenuPatience, app::api::ApiReason::Switching},
    }};
    static_assert(infra::rows_are_ordinal(kWaitRows, &WaitRow::kind));

private:
    struct Act {
        app::api::ApiChannel::Job job{};
        Wait wait{};
        os::Deadline due = os::Deadline::immediate();
        bool core_gone = false;

        void answer(const Answer& with) noexcept;
    };

    void take_() noexcept;

    [[nodiscard]] std::optional<Answer> ended_(const Act& act) noexcept;

    [[nodiscard]] std::optional<Answer> verdict_(const Act& act) noexcept;

    bool finish_tagged_(proto::CorrelationTag tag, const Answer& answer) noexcept;

    void cut_core_acts_() noexcept;
    template <class Notice>
    void notify_(const Notice& notice) noexcept;
    void publish_(const app::api::ApiSession& next) noexcept;
    void publish_loading_() noexcept;

    [[nodiscard]] std::optional<app::api::ApiReason> core_refusal_(
        proto::BindGeneration gen
    ) const noexcept;
    [[nodiscard]] bool replay_active_() const noexcept;

    [[nodiscard]] std::optional<app::api::ApiReason> slot_refusal_(
        proto::FileRowKind kind,
        proto::IoIndex index,
        std::optional<std::string_view> path
    ) noexcept;
    template <class Request>
    [[nodiscard]] Taken asked_(const Request& request, bool on_core) noexcept;
    [[nodiscard]] Taken volume_() const noexcept;

    app::api::ApiChannel::Worker jobs_;
    app::api::ApiNoticeLane::Producer notices_;
    xthread::WakeFlag& api_wake_;
    app::api::ApiSessionCell& session_cell_;
    const app::IdentityLatch& identity_;
    const app::ConfStrCell& conf_cell_;
    app::UiRequestRing& asks_;
    app::MglPump& mgl_;
    app::AudioLend audio_;
    ui::MenuModel& menu_;
    ui::PageContext& ctx_;
    const os::IClock& clock_;
    infra::OptRef<app::ScreenshotPump> shots_{};
    infra::OptRef<const app::ReplayStatusCell> replay_{};
    bool enabled_ = false;

    std::array<std::optional<Act>, app::api::kApiActs> acts_open_{};

    infra::FixedRing<proto::CorrelationTag, app::api::kApiActs> resets_{};
    app::api::ApiSession session_{};

    app::ConfStrText conf_scratch_{};
    infra::Tally acts_{};
    infra::Tally timeouts_{};
};

}
