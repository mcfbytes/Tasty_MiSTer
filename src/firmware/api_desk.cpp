// SPDX-License-Identifier: GPL-3.0-or-later
#include "api_desk.h"

#include <string_view>
#include <utility>

#include "app/identity_latch.h"
#include "app/mgl.h"
#include "app/mgl_pump.h"
#include "app/screenshot_pump.h"
#include "app/session_identity.h"
#include "app/ui_request.h"
#include "infra/message_sum.h"
#include "infra/path_parts.h"
#include "infra/wired_end.h"
#include "proto/item_table.h"
#include "proto/file_slots.h"
#include "proto/reset_edge.h"
#include "svc/asset_name.h"
#include "ui/menu_model.h"
#include "ui/page_context.h"

namespace mister::fw {

using namespace mister;
using app::api::ApiPhase;
using app::api::ApiReason;
using app::api::ApiSession;

namespace {

[[nodiscard]] app::api::ApiAnswer refusal(ApiReason reason) noexcept {
    return infra::make<app::api::ApiAnswer>(app::api::ApiAnswer::Refused{.reason = reason});
}

[[nodiscard]] ApiDesk::Taken refused(ApiReason reason) noexcept {
    return {.answer = refusal(reason)};
}

template <class Arm>
[[nodiscard]] ApiDesk::Taken waiting(const Arm& arm) noexcept {
    return {.wait = ApiDesk::Wait{arm}};
}

[[nodiscard]] constexpr const ApiDesk::WaitRow& row_of(const ApiDesk::Wait& wait) noexcept {
    return ApiDesk::kWaitRows[infra::ordinal(wait.kind())];
}

template <class Alternative>
[[nodiscard]] ApiDesk::Taken answered(const Alternative& answer) noexcept {
    return {.answer = infra::make<app::api::ApiAnswer>(answer)};
}

}

ApiDesk::ApiDesk(const Wiring& w) noexcept
    : jobs_(infra::wired_end(w.channel.worker(), "ApiChannel worker minted twice")),
      notices_(w.notices.producer()),
      api_wake_(w.api_wake.flag()),
      session_cell_(w.session),
      identity_(w.identity),
      conf_cell_(w.conf_str),
      asks_(w.asks),
      mgl_(w.mgl),
      audio_(w.audio),
      menu_(w.menu),
      ctx_(w.ctx),
      clock_(w.clock) {}

void ApiDesk::lend(app::ScreenshotPump& shots, const app::ReplayStatusCell& replay) noexcept {
    shots_ = infra::OptRef<app::ScreenshotPump>{shots};
    replay_ = infra::OptRef<const app::ReplayStatusCell>{replay};
}

void ApiDesk::serve() noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    if (!enabled_)
        return;
    take_();
    for (std::optional<Act>& slot : acts_open_) {
        const std::optional<Answer> verdict = slot ? verdict_(*slot) : std::nullopt;
        if (!verdict)
            continue;
        slot->answer(*verdict);
        slot.reset();
    }
}

void ApiDesk::on_pause() noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    publish_loading_();
}

void ApiDesk::on_stop() noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    for (std::optional<Act>& slot : acts_open_)
        slot.reset();
}

void ApiDesk::take_() noexcept {
    infra::Tally taken{};
    for (std::optional<Act>& slot : acts_open_) {
        if (slot)
            continue;
        if (taken == kNewActs)
            return;
        app::api::ApiChannel::Job job = jobs_.take();
        if (!job)
            return;
        taken.add();
        acts_.add();
        const Taken act = infra::dispatch<infra::AllRouted>(job->ask, *this);
        slot.emplace(
            Act{.job = std::move(job),
                .wait = act.wait,
                .due = os::Deadline::in(clock_, row_of(act.wait).patience)}
        );
        if (!act.answer)
            continue;
        slot->answer(*act.answer);
        slot.reset();
    }
}

std::optional<ApiDesk::Answer> ApiDesk::ended_(const Act& act) noexcept {
    switch (act.wait.kind()) {
        case Wait::Kind::Event:
            if (act.core_gone)
                return refusal(ApiReason::Stale);
            break;
        case Wait::Kind::Playlist: {
            const app::MglOutcome ended = mgl_.outcome(act.wait.as<Wait::OnPlaylist>()->ticket);
            if (ended.verdict == app::MglVerdict::Failed)
                return Answer::refused(ended.why);
            if (ended.verdict == app::MglVerdict::Played)
                return infra::make<Answer>(Answer::Loaded{.gen = session_.gen});
            break;
        }
        case Wait::Kind::Shot: {
            const app::ShotOutcome ended = shots_->outcome(act.wait.as<Wait::OnShot>()->ticket);
            if (ended.verdict == app::ShotVerdict::Written)
                return infra::make<Answer>(Answer::Shot{.name = ended.name});
            if (ended.verdict == app::ShotVerdict::Exists)
                return refusal(ApiReason::Exists);
            if (ended.verdict == app::ShotVerdict::Failed)
                return Answer::refused(Errc::io);
            break;
        }
        case Wait::Kind::Menu:
            if (menu_.menu_up())
                return infra::make<Answer>(Answer::Menu{.depth = menu_.stack().open_pages()});
            break;
        case Wait::Kind::kCount:
            break;
    }
    return std::nullopt;
}

std::optional<ApiDesk::Answer> ApiDesk::verdict_(const Act& act) noexcept {
    std::optional<Answer> ended = ended_(act);
    if (ended || !act.due.expired(clock_))
        return ended;
    timeouts_.add();
    return refusal(row_of(act.wait).expired);
}

void ApiDesk::Act::answer(const Answer& with) noexcept {
    job->answer = with;
    job.complete();
}

bool ApiDesk::finish_tagged_(proto::CorrelationTag tag, const Answer& answer) noexcept {
    if (!tag)
        return false;
    for (std::optional<Act>& slot : acts_open_) {
        const auto event = slot ? slot->wait.as<Wait::OnEvent>() : std::nullopt;
        if (!event || event->tag != tag)
            continue;
        slot->answer(answer);
        slot.reset();
        return true;
    }
    return false;
}

void ApiDesk::cut_core_acts_() noexcept {
    for (std::optional<Act>& slot : acts_open_) {
        const auto event = slot ? slot->wait.as<Wait::OnEvent>() : std::nullopt;
        if (event && event->on_core)
            slot->core_gone = true;
    }
}

bool ApiDesk::replay_active_() const noexcept {
    if (!replay_)
        return false;
    const app::ReplayStatusCell::Sample status = replay_->sample();
    return status && status.value.level != app::ReplayLevel::Idle;
}

std::optional<ApiReason> ApiDesk::core_refusal_(proto::BindGeneration gen) const noexcept {
    switch (session_.phase) {
        case ApiPhase::None:
        case ApiPhase::Loading:
            return ApiReason::Switching;
        case ApiPhase::Failed:
            return ApiReason::CoreFailed;
        case ApiPhase::Running:
            break;
    }
    if (gen != session_.gen)
        return ApiReason::Stale;
    if (replay_active_())
        return ApiReason::SessionActive;
    return std::nullopt;
}

std::optional<ApiReason> ApiDesk::slot_refusal_(
    proto::FileRowKind kind,
    proto::IoIndex index,
    std::optional<std::string_view> path
) noexcept {
    if (conf_cell_.sample_into(conf_scratch_) == 0 || conf_scratch_.truncated)
        return ApiReason::NotFound;
    const auto table = proto::ItemTable::parse(conf_scratch_.view());
    if (!table)
        return ApiReason::NotFound;
    const proto::FileSlots slots = proto::FileSlots::of(*table);

    infra::OptRef<const proto::ConfStrEntry> drawn{};
    for (const proto::ConfStrEntry& row : slots.rows()) {
        if (row.kind != kind)
            continue;
        const bool file = kind == proto::FileRowKind::File;
        const proto::IoIndex at = file ? proto::FileSlotDigit::or_zero(row.digit).io_index()
                                       : row.ioctl_index;
        if (at == index)
            drawn = infra::OptRef<const proto::ConfStrEntry>{row};
    }
    if (!drawn)
        return ApiReason::NotFound;
    if (path && !svc::asset_name::extension_matches(infra::basename(*path), drawn->ext))
        return ApiReason::BadFormat;
    return std::nullopt;
}

template <class Request>
ApiDesk::Taken ApiDesk::asked_(const Request& request, bool on_core) noexcept {
    const proto::CorrelationTag tag = asks_.push(request);
    if (!tag)
        return refused(ApiReason::Switching);
    return waiting(Wait::OnEvent{.tag = tag, .on_core = on_core});
}

ApiDesk::Taken ApiDesk::on(const Ask::LoadCore& a) noexcept {
    if (replay_active_())
        return refused(ApiReason::SessionActive);
    const app::XmlKind kind = app::xml_kind_of(a.path.view());
    if (kind == app::XmlKind::Mgl) {
        if (!mgl_.take_playlist(a.path.view()))
            return refused(ApiReason::BadFormat);
        return waiting(Wait::OnPlaylist{mgl_.ticket()});
    }
    const Taken asked = asked_(app::UiRequest::LoadCore{.path = a.path, .xml = kind}, false);

    if (!asked.answer)
        mgl_.withdraw();
    return asked;
}

ApiDesk::Taken ApiDesk::on(const Ask::Launch& a) noexcept {
    if (replay_active_())
        return refused(ApiReason::SessionActive);
    app::Mgl doc{.slot = a.slot, .index = a.index, .delay_s = a.delay_s};
    (void)doc.rbf.assign(a.core.view());
    (void)doc.path.assign(a.path.view());
    if (!mgl_.take_parsed(doc))
        return refused(ApiReason::BadFormat);
    return waiting(Wait::OnPlaylist{mgl_.ticket()});
}

ApiDesk::Taken ApiDesk::on(const Ask::Reset& a) noexcept {
    if (const auto why = core_refusal_(a.gen))
        return refused(*why);

    const proto::CorrelationTag tag = asks_.push(
        app::UiRequest::ResetCore{
            .edge = proto::ResetEdge::osd_toggle(proto::kResetBit, false),
            .scope = {a.gen}
        }
    );
    if (!tag)
        return refused(ApiReason::Switching);
    resets_.push_newest(tag);
    return answered(Answer::Accepted{});
}

ApiDesk::Taken ApiDesk::on(const Ask::LoadFile& a) noexcept {
    if (const auto why = core_refusal_(a.gen))
        return refused(*why);
    if (const auto why = slot_refusal_(proto::FileRowKind::File, a.index.io_index(), a.path.view()))
        return refused(*why);
    return asked_(
        app::UiRequest::LoadFileByDigit{.digit = a.index, .scope = {a.gen}, .path = a.path},
        true
    );
}

ApiDesk::Taken ApiDesk::on(const Ask::Mount& a) noexcept {
    if (const auto why = core_refusal_(a.gen))
        return refused(*why);
    if (const auto why = slot_refusal_(proto::FileRowKind::Mount, a.index, a.path.view()))
        return refused(*why);
    return asked_(
        app::UiRequest::MountImage{.index = a.index, .scope = {a.gen}, .path = a.path},
        true
    );
}

ApiDesk::Taken ApiDesk::on(const Ask::Unmount& a) noexcept {
    if (const auto why = core_refusal_(a.gen))
        return refused(*why);
    if (const auto why = slot_refusal_(proto::FileRowKind::Mount, a.index, std::nullopt))
        return refused(*why);
    return asked_(app::UiRequest::UnmountImage{.index = a.index, .scope = {a.gen}}, true);
}

ApiDesk::Taken ApiDesk::on(const Ask::OpenMenu&) noexcept {
    if (session_.phase == ApiPhase::Loading)
        return refused(ApiReason::Switching);
    menu_.open_menu(ctx_);
    if (menu_.menu_up())
        return answered(Answer::Menu{.depth = menu_.stack().open_pages()});
    return waiting(Wait::OnMenu{});
}

ApiDesk::Taken ApiDesk::on(const Ask::CloseMenu&) noexcept {
    menu_.close_osd(ctx_);

    if (menu_.osd_open())
        return refused(ApiReason::ConsoleOpen);
    return answered(Answer::Menu{});
}

ApiDesk::Taken ApiDesk::on(const Ask::Screenshot& a) noexcept {
    if (!shots_)
        return {.answer = Answer::refused(Errc::seat_absent)};
    const std::optional<app::ShotTicket> ticket = shots_->take_ticketed(a.name, a.scaled);
    if (!ticket)
        return refused(ApiReason::Busy);
    return waiting(Wait::OnShot{*ticket});
}

ApiDesk::Taken ApiDesk::on(const Ask::SetVolume& a) noexcept {
    audio_.pump.set_attenuation(a.attenuation, audio_.wire);
    return volume_();
}

ApiDesk::Taken ApiDesk::on(const Ask::MuteAudio& a) noexcept {
    audio_.pump.set_mute(a.on, audio_.wire);
    return volume_();
}

ApiDesk::Taken ApiDesk::volume_() const noexcept {
    return answered(
        Answer::Volume{
            .attenuation = audio_.pump.model().attenuation(),
            .muted = audio_.pump.model().muted()
        }
    );
}

ApiDesk::Taken ApiDesk::misrouted(const Ask&) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    return {.answer = Answer::refused(Errc::contract)};
}

template <class Notice>
void ApiDesk::notify_(const Notice& notice) noexcept {
    if (!enabled_)
        return;
    notices_.push(notice);
    api_wake_.kick_if_armed();
}

void ApiDesk::publish_(const ApiSession& next) noexcept {
    if (next == session_)
        return;
    session_ = next;
    if (enabled_)
        session_cell_.publish(session_);
}

void ApiDesk::publish_loading_() noexcept {
    publish_(ApiSession{.phase = ApiPhase::Loading, .gen = session_.gen});
}

void ApiDesk::on_core_loaded(proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    ApiSession next{.phase = ApiPhase::Running, .gen = session_.gen};

    if (conf_cell_.sample_into(conf_scratch_) != 0)
        next.gen = conf_scratch_.gen;
    if (const std::optional<app::SessionIdentity> id = identity_.copy()) {
        next.name = id->core;
        next.conf_name = id->conf_name;
        if (id->game_id.writes())
            next.game_id = id->game_id.body();
    }
    publish_(next);
    cut_core_acts_();
    (void)finish_tagged_(tag, infra::make<Answer>(Answer::Loaded{.gen = session_.gen}));
}

void ApiDesk::on_session_over(proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    publish_(ApiSession{.phase = ApiPhase::Failed, .gen = session_.gen});
    cut_core_acts_();
    (void)finish_tagged_(tag, refusal(ApiReason::CoreFailed));
}

void ApiDesk::on_request_done(proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    (void)finish_tagged_(tag, infra::make<Answer>(Answer::Done{}));
}

void ApiDesk::on_request_refused(proto::CorrelationTag tag, Errc why) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    if (!tag || finish_tagged_(tag, Answer::refused(why)))
        return;
    const auto reset = resets_.oldest_where([tag](const proto::CorrelationTag& asked) {
        return asked == tag;
    });
    if (!reset)
        return;
    *reset = proto::kUncaused;
    notify_(app::api::ApiNotice::Refused{app::api::reason_of(why)});
}

void ApiDesk::on_mount_refused(
    proto::CorrelationTag tag,
    const app::Event::MountRefused& refused
) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    notify_(app::api::ApiNotice::MountRefused{.slot = refused.slot, .reason = refused.reason});
    (void)finish_tagged_(tag, refusal(ApiReason::BadFormat));
}

void ApiDesk::on_advisory(Errc why) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    notify_(app::api::ApiNotice::Advisory{why});
}

void ApiDesk::on_info(proto::CorrelationTag tag, app::InfoId id) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    notice_info(id);
    if (id == app::InfoId::ImageMountFailed)
        (void)finish_tagged_(tag, refusal(ApiReason::BadFormat));
}

void ApiDesk::notice_info(app::InfoId id) noexcept {
    TASTY_SEAT_BODY(ApiDesk);
    if (app::api::text_key_of(id))
        notify_(app::api::ApiNotice::Info{id});
}

}
