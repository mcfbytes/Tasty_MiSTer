// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_define_wizard_page.h"

#include <linux/input-event-codes.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

#include "app/hd/page_description.h"
#include "app/input/capture_arm.h"
#include "app/input/device_roster.h"
#include "app/input/joymap_ends.h"
#include "app/map_sources.h"
#include "os/clock.h"
#include "svc/config/ini_edit.h"
#include "svc/config/menu_confirm.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_value.h"
#include "ui/controller_port.h"
#include "ui/draw_classic.h"
#include "ui/device_faces.h"
#include "ui/joymap_page.h"
#include "ui/key_decoder.h"
#include "ui/engine_core.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/settings/settings_port.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using Act = DefineSession::Act;
using Phase = DefineSession::Phase;

constexpr std::array<proto::OsdRow, 3> kLineRows{
    proto::OsdRow{3},
    proto::OsdRow{5},
    proto::OsdRow{7}
};

constexpr svc::EvdevCode kUserTap{KEY_ALTERASE};
constexpr svc::EvdevCode kSkipKey{KEY_SPACE};
constexpr svc::EvdevCode kUndefineKey{KEY_DELETE};
constexpr svc::EvdevCode kClearAllKey{KEY_END};
constexpr svc::EvdevCode kResetKey{KEY_HOME};
constexpr svc::EvdevCode kFinishKey{KEY_ENTER};
constexpr svc::EvdevCode kFinishPadKey{KEY_KPENTER};

bool pressed(const UiEvent& ev, svc::EvdevCode key) noexcept {
    return KeyDecoder::is_make(ev.raw, key);
}

std::string_view title_of(DefineSession::Pass pass) noexcept {
    switch (pass) {
        case DefineSession::Pass::System:
            return "Define buttons";
        case DefineSession::Pass::Core:
            return "Define core buttons";
        case DefineSession::Pass::Alt:
            return "Define alternative buttons";
    }
    return {};
}

std::string_view footer_of(Phase phase) noexcept {
    switch (phase) {
        case Phase::Prompt:
        case Phase::Swap:
            return "Menu: Skip   Hold Menu: Cancel";
        case Phase::AskAlt:
            return "Any button: Yes   Menu: No";
        case Phase::Pick:
        case Phase::Lost:
            return "Back: Cancel";
        case Phase::Done:
        case Phase::Cancelled:
            return {};
    }
    return {};
}

std::string_view help_of(Phase phase) noexcept {
    switch (phase) {
        case Phase::Pick:
            return "The first button pressed picks the controller; the others keep playing.";
        case Phase::Prompt:
            return "Press the lit part. Tap Menu to skip it, hold Menu to cancel.";
        case Phase::Lost:
            return "Plug the controller back in to go on where it left off.";
        case Phase::Swap:
            return "Press the face button that should confirm in the menu.";
        case Phase::AskAlt:
            return "The core's buttons are saved. Each can also have a second, alternative button.";
        case Phase::Done:
        case Phase::Cancelled:
            return {};
    }
    return {};
}

}

HdDefineWizardPage::HdDefineWizardPage(Spec spec) : spec_(std::move(spec)) {}

void HdDefineWizardPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    disarm_(at);
}

PageId HdDefineWizardPage::id() const {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    return PageId::HdDefineWizard;
}

void HdDefineWizardPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(HdDefineWizardPage);

    const bool core_pass = spec_.first != DefineSession::Pass::System;
    if (!at.ctx.controllers
        || !at.ctx.joymap
        || !at.ctx.clock
        || (core_pass && spec_.core.empty())) {
        refusals_.add();
        done_ = true;
        return;
    }
    session_.emplace(
        spec_.first,
        define_prompts(spec_.first, spec_.j_names),
        spec_.only,
        JoyMapBlob{},
        at.ctx.clock->now()
    );
    arm_pick_(at);
}

std::string_view HdDefineWizardPage::scope_core_() const noexcept {
    return spec_.first == DefineSession::Pass::System ? std::string_view{}
                                                      : std::string_view{spec_.core};
}

void HdDefineWizardPage::arm_pick_(PageCall& at) {
    const app::CaptureToken last = at.ctx.joymap->arm.sample().value.token;
    pick_token_ = last.next();
    at.ctx.joymap->arm.publish(
        app::input::CaptureArm{
            .token = *pick_token_,
            .armed = true,
            .mode = app::input::CaptureMode::OneHit
        }
    );
    at.ctx.joymap->input_ctrl.kick();
}

bool HdDefineWizardPage::arm_stream_(PageCall& at) {
    pick_token_.reset();
    token_ = at.ctx.controllers->stream(session_->lock()->key);
    return token_.has_value();
}

void HdDefineWizardPage::disarm_(PageCall& at) {
    if (token_ && at.ctx.controllers)
        at.ctx.controllers->disarm();
    token_.reset();
    if (pick_token_ && at.ctx.joymap) {
        at.ctx.joymap->arm.publish(app::input::CaptureArm{.token = *pick_token_, .armed = false});
        at.ctx.joymap->input_ctrl.kick();
    }
    pick_token_.reset();
}

Transition HdDefineWizardPage::apply_(Act act, PageCall& at) {
    switch (act) {
        case Act::None:
        case Act::Redescribe:
            return Transition{};
        case Act::Rearm:
            if (session_->phase() == Phase::Pick) {
                arm_pick_(at);
                return Transition{};
            }
            if (arm_stream_(at))
                return Transition{};
            refusals_.add();
            return leave_(false, at);
        case Act::Store:
            if (store_(at))
                return Transition{};
            refusals_.add();
            return leave_(false, at);
        case Act::Save:
            return leave_(true, at);
        case Act::Leave:
            return leave_(false, at);
    }
    return Transition{};
}

bool HdDefineWizardPage::store_(PageCall& at) {
    if (!session_ || !session_->lock() || !at.ctx.writes)
        return false;
    if (!persist_joymap(*session_->lock(), scope_core_(), session_->blob().words(), *at.ctx.writes))
        return false;
    saved_ = true;
    return true;
}

Transition HdDefineWizardPage::leave_(bool save, PageCall& at) {
    disarm_(at);
    done_ = true;
    if (!save || !session_ || !session_->lock())
        return Transition::pop();
    if (!store_(at))
        refusals_.add();
    if (const std::optional<svc::MenuConfirm> face = session_->swap_answer()) {
        if (!persist_swap_(*face, at))
            refusals_.add();
    }
    return Transition::pop();
}

bool HdDefineWizardPage::persist_swap_(svc::MenuConfirm confirm, PageCall& at) {
    if (!at.ctx.settings || !at.ctx.clock)
        return false;
    const svc::SettingNumber value = svc::SettingNumber::of_enum(confirm);
    const svc::IniEdit edit{
        .id = svc::SettingId::MenuSwapConfirm,
        .scope = svc::IniScope::global(),
        .edit = svc::SettingEdit::assign(svc::SettingValue::number(value))
    };
    return at.ctx.settings->set(edit, at.ctx.clock->now());
}

Transition HdDefineWizardPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    if (done_)
        return Transition::pop();
    if (!session_)
        return Transition{};
    const DefineSession::Clock::time_point now = at.ctx.clock->now();
    Act act = Act::None;
    const app::input::DeviceRoster* roster = at.ctx.controllers->roster();
    if (roster != nullptr && session_->lock()) {
        if (const auto entry = roster->find(session_->lock()->key))
            device_ = device_name_shown(at.ctx, *entry);
    }
    const std::optional<app::input::CaptureFrame>& frame = at.ctx.controllers->frame();
    const bool ours = frame && token_ && frame->token == *token_;
    switch (session_->phase()) {
        case Phase::Pick: {
            app::input::CaptureHit hit{};
            if (!pick_token_ || !hit_reader_.take_if_changed(at.ctx.joymap->hit, hit))
                break;
            if (hit.token != *pick_token_)
                break;
            act = session_->on_hit(hit, now);

            if (session_->phase() == Phase::Prompt) {
                const app::input::CaptureHit& lock = *session_->lock();
                const app::MapSources from = map_sources(at.ctx);
                const std::optional<JoyMapBlob> base = load_joymap(lock, scope_core_(), from);
                if (base)
                    session_->rebase(*base);
                if (spec_.first != DefineSession::Pass::System) {
                    if (const std::optional<JoyMapBlob> sys = load_joymap(lock, {}, from))
                        session_->menu_from(*sys);
                }
            }
            break;
        }
        case Phase::Prompt:
        case Phase::Swap:
        case Phase::AskAlt:
            if (ours)
                act = session_->on_frame(*frame, now);
            seen_gone_ = false;
            break;
        case Phase::Lost: {

            if (ours && frame->state == app::input::FrameState::Live) {
                act = session_->on_back(now);
            } else if (roster != nullptr) {
                const bool listed = roster->find(session_->lock()->key).has_value();
                if (!listed)
                    seen_gone_ = true;
                if (listed && seen_gone_)
                    act = session_->on_back(now);
            }
            break;
        }
        case Phase::Done:
        case Phase::Cancelled:
            break;
    }
    if (act == Act::None)
        act = session_->tick(now);
    return apply_(act, at);
}

Transition HdDefineWizardPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    if (done_ || !session_) {
        if (ev.buttons.intersects({UiEvent::Select | UiEvent::Menu | UiEvent::Back}))
            return Transition::pop();
        return Transition{};
    }
    const DefineSession::Clock::time_point now = at.ctx.clock->now();

    if (pressed(ev, kUserTap) || pressed(ev, kSkipKey))
        return apply_(session_->skip(now), at);
    if (pressed(ev, kUndefineKey))
        return apply_(session_->undefine(now), at);
    if (pressed(ev, kClearAllKey))
        return apply_(session_->clear_all(now), at);
    if (pressed(ev, kResetKey))
        return apply_(session_->reset_to_default(now), at);
    if (pressed(ev, kFinishKey) || pressed(ev, kFinishPadKey))
        return apply_(session_->finish(now), at);

    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Back}))
        return apply_(session_->cancel(), at);
    return Transition{};
}

PageFacts HdDefineWizardPage::facts() const {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    PageFacts f{};

    f.wake_every_round = !done_;
    f.allows_global_hotkeys = false;
    return f;
}

infra::Tally HdDefineWizardPage::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    return refusals_;
}

bool HdDefineWizardPage::describe(app::hd::PageDescription& out, const PageView&) const {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    app::hd::PageDescription desc{};
    (void)desc.title.assign(title_of(session_ ? session_->pass() : spec_.first));
    desc.shape = app::hd::PageDescription::Shape::Canvas;
    desc.confirm = out.confirm;
    if (!session_) {
        desc.canvas.kind = app::hd::CanvasModel::Kind::PadPrompt;
        (void)desc.canvas.prompt.assign("Not available");
        out = desc;
        return true;
    }
    desc.canvas = session_->canvas();
    (void)desc.canvas.device.assign(device_);
    (void)desc.footer.assign(footer_of(session_->phase()));
    (void)desc.help.assign(help_of(session_->phase()));
    out = desc;
    return true;
}

bool HdDefineWizardPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(HdDefineWizardPage);
    (void)out.page.title.assign(title_of(session_ ? session_->pass() : spec_.first));
    out.title_arrow = OsdRenderer::kArrowNone;
    const app::hd::CanvasModel canvas = session_ ? session_->canvas() : app::hd::CanvasModel{};
    const app::hd::StepLabel step = canvas.step.label();
    const std::array<std::string_view, kLineRows.size()> lines{
        session_ ? canvas.prompt.view() : std::string_view{"Not available"},
        step.view(),
        session_ ? footer_of(session_->phase()) : std::string_view{}
    };
    RowCount total{};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].empty())
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd.kind = app::hd::PageDescription::RowKind::Text;
        (void)r.hd.label.assign(lines[i]);
        r.classic = classic_row(kLineRows[i], lines[i], {.arrow = OsdRenderer::kArrowNone});
        if (!out.push(r))
            break;
        total += kOneRow;
    }
    out.page.first = RowIndex{};
    out.page.total = total;
    return true;
}

}
