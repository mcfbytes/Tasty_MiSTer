// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/define_session.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <utility>

#include "infra/affine.h"
#include "infra/indexed_array.h"
#include "infra/tally.h"
#include "ui/input_code_names.h"

namespace mister::ui {

namespace {

using app::hd::PadPart;
using app::input::AxisLevel;
using app::input::CaptureFrame;

constexpr BlobWord kOsdToggle{20};
constexpr BlobWord kAxis1X{24};
constexpr BlobWord kAxis1Y{25};
constexpr BlobWord kAxis2X{26};
constexpr BlobWord kAxis2Y{27};

constexpr BlobWord kDirectionsEnd{4};

constexpr svc::EvdevCode kDefaultMenu{BTN_MODE};

constexpr AxisLevel kDeflected = AxisLevel::kFull.halved();

struct WordPart {
    BlobWord word;
    PadPart part;
};

constexpr WordPart kWordParts[] = {
    {BlobWord{0}, PadPart::DpadRight},
    {BlobWord{1}, PadPart::DpadLeft},
    {BlobWord{2}, PadPart::DpadDown},
    {BlobWord{3}, PadPart::DpadUp},
    {BlobWord{4}, PadPart::East},
    {BlobWord{5}, PadPart::South},
    {BlobWord{6}, PadPart::North},
    {BlobWord{7}, PadPart::West},
    {BlobWord{8}, PadPart::L1},
    {BlobWord{9}, PadPart::R1},
    {BlobWord{10}, PadPart::Select},
    {BlobWord{11}, PadPart::Start},
    {kOsdToggle, PadPart::Menu},
    {JoyMapBlob::kCntOk, PadPart::East},
    {JoyMapBlob::kCntEsc, PadPart::South},
    {kAxis1X, PadPart::LeftStick},
    {kAxis1Y, PadPart::LeftStick},
    {kAxis2X, PadPart::RightStick},
    {kAxis2Y, PadPart::RightStick},
};

PadPart word_part(DefineSession::Pass pass, BlobWord word) noexcept {
    if (pass != DefineSession::Pass::System && word >= kDirectionsEnd)
        return PadPart::None;
    for (const WordPart& row : kWordParts) {
        if (row.word == word)
            return row.part;
    }
    return PadPart::None;
}

svc::EvdevCode button_of(DefineSession::Pass pass, const JoyMapBlob& blob, BlobWord word) {
    return pass == DefineSession::Pass::System ? blob.code(word)
                                               : blob.half(word, WordHalf::Primary);
}

void prompt_text(
    FixedStr<64, StrFit::Clip>& out,
    const JoyMapPrompt& p,
    const JoyMapBlob& blob,
    DefineSession::Pass pass
) {
    svc::EvdevCode now{};
    FixedStr<24, StrFit::Clip> now_name{};
    switch (p.kind) {
        case PromptKind::Button:
            (void)out.assign("Press ");
            (void)out.append(p.text());
            now = button_of(pass, blob, p.word);
            now_name = input_code_label(now);
            break;
        case PromptKind::Alt:
            (void)out.assign("Press another button for ");
            (void)out.append(p.text());
            now = blob.half(p.word, WordHalf::Alternative);
            now_name = input_code_label(now);
            break;
        case PromptKind::Axis:

            (void)out.assign("Move ");
            (void)out.append(p.text());
            (void)out.append(" all the way");
            return;
        case PromptKind::Menu:
            (void)out.assign("Press the menu button, or two together");
            now = blob.menu()[0];
            now_name = input_code_label(now);
            break;
        case PromptKind::DpadTest:
        case PromptKind::StickTest:
            return;
    }
    if (now.is_unset())
        return;
    (void)out.append(" (now ");
    (void)out.append(now_name.view());
    (void)out.append(")");
}

JoyMapPrompt prompt_of(BlobWord word, std::string_view name, PromptKind kind) {
    JoyMapPrompt p{};
    p.word = word;
    (void)p.name.assign(name);
    p.kind = kind;
    return p;
}

}

std::vector<JoyMapPrompt> define_prompts(DefineSession::Pass pass, std::string_view j_names) {
    switch (pass) {
        case DefineSession::Pass::System: {
            std::vector<JoyMapPrompt> out;
            out.push_back(prompt_of(kOsdToggle, "MENU BUTTON", PromptKind::Menu));
            for (const JoyMapPrompt& p : build_joymap_prompts(MapScope::System, {}))
                out.push_back(p);
            out.push_back(prompt_of(kAxis1X, "LEFT STICK LEFT/RIGHT", PromptKind::Axis));
            out.push_back(prompt_of(kAxis1Y, "LEFT STICK UP/DOWN", PromptKind::Axis));
            out.push_back(prompt_of(kAxis2X, "RIGHT STICK LEFT/RIGHT", PromptKind::Axis));
            out.push_back(prompt_of(kAxis2Y, "RIGHT STICK UP/DOWN", PromptKind::Axis));
            return out;
        }
        case DefineSession::Pass::Core:
            return asked_core_prompts(j_names);
        case DefineSession::Pass::Alt: {
            std::vector<JoyMapPrompt> out = asked_core_prompts(j_names);
            for (JoyMapPrompt& p : out)
                p.kind = PromptKind::Alt;
            return out;
        }
    }
    return {};
}

DefineSession::DefineSession(
    Pass pass,
    std::vector<JoyMapPrompt> prompts,
    std::optional<svc::KeyHash> only,
    JoyMapBlob start,
    Clock::time_point now
)
    : pass_(pass),
      prompts_(std::move(prompts)),
      only_(only),
      start_(start),
      blob_(start),
      last_step_(now) {}

DefineSession::Act DefineSession::on_hit(const app::input::CaptureHit& hit, Clock::time_point now) {
    if (phase_ != Phase::Pick)
        return Act::None;
    last_step_ = now;

    if (only_ && hit.key != *only_)
        return Act::Rearm;
    if (prompts_.empty()) {
        phase_ = Phase::Cancelled;
        return Act::Leave;
    }
    lock_ = hit;
    phase_ = Phase::Prompt;
    cur_ = PromptAt{};
    last_.reset();
    forget_presses_();
    return Act::Rearm;
}

void DefineSession::rebase(const JoyMapBlob& base) noexcept {
    if (phase_ != Phase::Pick && (phase_ != Phase::Prompt || cur_ != PromptAt{}))
        return;
    start_ = base;
    blob_ = base;
}

void DefineSession::menu_from(const JoyMapBlob& system_map) noexcept {
    system_menu_ = system_map.menu();
}

DefineSession::Act DefineSession::on_frame(const CaptureFrame& frame, Clock::time_point now) {
    if (phase_ != Phase::Prompt && phase_ != Phase::Swap && phase_ != Phase::AskAlt)
        return Act::None;
    if (!lock_ || frame.device != lock_->key)
        return Act::None;
    if (frame.state == app::input::FrameState::Lost) {
        resume_ = phase_;
        phase_ = Phase::Lost;
        forget_presses_();
        return Act::Redescribe;
    }

    const bool made = frame.presses != (last_ ? last_->presses : infra::Tally{});
    last_ = frame;
    if (made)
        last_step_ = now;
    if (phase_ == Phase::Prompt && asked_().kind == PromptKind::Menu)
        return capture_menu_(frame, made, now);
    switch (menu_verb_(frame, made, now)) {
        case MenuVerb::Skip:
            return skip(now);
        case MenuVerb::Cancel:
            return cancel();
        case MenuVerb::Held:
            return Act::None;
        case MenuVerb::None:
            break;
    }
    if (made && is_menu_key_(frame.last_press)) {

        if (menu_keys_()[1].is_unset())
            return skip(now);
        pending_ = frame.last_press;
        return Act::None;
    }
    if (pending_ && !frame.holds(*pending_)) {
        const svc::EvdevCode code = *pending_;
        pending_.reset();
        if (phase_ == Phase::AskAlt)
            return answer_alt(true, now);
        return phase_ == Phase::Swap ? answer_face_(code) : capture_(code, now);
    }

    if (phase_ == Phase::AskAlt)
        return made ? answer_alt(true, now) : Act::None;
    if (phase_ == Phase::Swap)
        return made ? answer_face_(frame.last_press) : Act::None;
    if (asked_().kind == PromptKind::Axis)
        return capture_axis_(frame, now);
    return made ? capture_(frame.last_press, now) : Act::None;
}

DefineSession::Act DefineSession::on_back(Clock::time_point now) {
    if (phase_ != Phase::Lost)
        return Act::None;
    phase_ = resume_;
    last_.reset();
    forget_presses_();
    last_step_ = now;
    return Act::Rearm;
}

DefineSession::Act DefineSession::skip(Clock::time_point now) {
    if (phase_ == Phase::Prompt)
        return advance_(now);
    if (phase_ == Phase::AskAlt)
        return answer_alt(false, now);
    if (phase_ == Phase::Swap) {

        phase_ = Phase::Done;
        return Act::Save;
    }
    return Act::None;
}

DefineSession::Act DefineSession::undefine(Clock::time_point now) {
    if (phase_ != Phase::Prompt)
        return Act::None;
    clear_prompt_(asked_());
    return advance_(now);
}

DefineSession::Act DefineSession::clear_all(Clock::time_point now) {
    if (phase_ != Phase::Prompt && phase_ != Phase::Swap)
        return Act::None;
    for (const JoyMapPrompt& p : prompts_)
        clear_prompt_(p);
    restart_(now);
    return Act::Redescribe;
}

DefineSession::Act DefineSession::reset_to_default(Clock::time_point now) {
    if (phase_ != Phase::Prompt && phase_ != Phase::Swap)
        return Act::None;
    blob_ = start_;
    restart_(now);
    return Act::Redescribe;
}

DefineSession::Act DefineSession::finish(Clock::time_point now) {
    if (phase_ == Phase::Swap)
        return skip(now);
    if (phase_ == Phase::AskAlt)
        return answer_alt(true, now);
    if (phase_ != Phase::Prompt)
        return Act::None;
    forget_presses_();
    cur_ = end_at_();
    last_step_ = now;
    return end_();
}

DefineSession::Act DefineSession::cancel() {
    phase_ = Phase::Cancelled;
    forget_presses_();
    return Act::Leave;
}

DefineSession::Act DefineSession::answer_swap(svc::MenuConfirm confirm) {
    if (phase_ != Phase::Swap)
        return Act::None;
    swap_ = confirm;
    phase_ = Phase::Done;
    return Act::Save;
}

DefineSession::Act DefineSession::answer_alt(bool yes, Clock::time_point now) {
    if (phase_ != Phase::AskAlt)
        return Act::None;
    if (!yes) {
        phase_ = Phase::Done;
        return Act::Leave;
    }
    pass_ = Pass::Alt;
    for (JoyMapPrompt& p : prompts_)
        p.kind = PromptKind::Alt;
    start_ = blob_;
    restart_(now);
    return Act::Redescribe;
}

DefineSession::Act DefineSession::tick(Clock::time_point now) {
    if (phase_ == Phase::Done || phase_ == Phase::Cancelled)
        return Act::None;

    if (menu_down_ && now - *menu_down_ >= kCancelHold)
        return cancel();
    if (now - last_step_ >= kIdle)
        return cancel();
    return Act::None;
}

app::hd::CanvasModel DefineSession::canvas() const {
    app::hd::CanvasModel c{};
    c.kind = app::hd::CanvasModel::Kind::PadPrompt;
    if (last_ && last_->state == app::input::FrameState::Live) {
        for (const svc::EvdevCode h : last_->held) {
            if (h.is_unset())
                break;
            const PadPart part = part_of_(h);
            if (part != PadPart::None)
                c.held = c.held.with(part);
        }
    }

    const std::size_t steps = prompts_.size() + (pass_ == Pass::System ? 1u : 0u);
    switch (phase_) {
        case Phase::Pick:
            (void)c.prompt.assign("Press any button on the controller to define");
            break;
        case Phase::Prompt: {
            if (!asking_())
                break;
            const JoyMapPrompt& p = asked_();
            c.highlight = p.kind == PromptKind::Menu ? PadPart::Menu : word_part(pass_, p.word);
            c.step = app::hd::StepCount{cur_.step(), app::hd::StepNumber::clamped(steps)};
            prompt_text(c.prompt, p, blob_, pass_);
            break;
        }
        case Phase::Lost:
            c.step = app::hd::StepCount{
                asking_() ? cur_.step() : app::hd::StepNumber::clamped(steps),
                app::hd::StepNumber::clamped(steps)
            };
            (void)c.prompt.assign("Controller disconnected: reconnect it to go on");
            break;
        case Phase::Swap:
            c.step = app::hd::StepCount{
                app::hd::StepNumber::clamped(steps),
                app::hd::StepNumber::clamped(steps)
            };
            (void)c.prompt.assign("Press the button that confirms in the menu");
            break;
        case Phase::AskAlt:
            (void)c.prompt.assign("Saved. Alternative buttons too? Any button: yes");
            break;
        case Phase::Done:
            (void)c.prompt.assign("Saved");
            break;
        case Phase::Cancelled:
            (void)c.prompt.assign("Not saved");
            break;
    }
    return c;
}

DefineSession::MenuVerb DefineSession::menu_verb_(
    const CaptureFrame& f,
    bool made,
    Clock::time_point now
) {
    const std::array<svc::EvdevCode, 2> keys = menu_keys_();
    const bool down = f.holds(keys[0]) && (keys[1].is_unset() || f.holds(keys[1]));
    if (down) {
        if (!menu_down_) {

            if (!made || !is_menu_key_(f.last_press))
                return MenuVerb::None;
            menu_down_ = now;
            pending_.reset();
        }
        return now - *menu_down_ >= kCancelHold ? MenuVerb::Cancel : MenuVerb::Held;
    }
    if (!menu_down_)
        return MenuVerb::None;
    const auto held_for = now - *menu_down_;
    menu_down_.reset();
    return held_for >= kCancelHold ? MenuVerb::Cancel : MenuVerb::Skip;
}

std::array<svc::EvdevCode, 2> DefineSession::menu_keys_() const noexcept {

    std::array<svc::EvdevCode, 2> keys = pass_ == Pass::System ? blob_.menu() : system_menu_;
    if (keys[0].is_unset())
        return {kDefaultMenu, svc::EvdevCode{}};
    if (keys[1] == keys[0])
        keys[1] = svc::EvdevCode{};
    return keys;
}

bool DefineSession::is_menu_key_(svc::EvdevCode code) const noexcept {
    const std::array<svc::EvdevCode, 2> keys = menu_keys_();
    return !code.is_unset() && (code == keys[0] || code == keys[1]);
}

DefineSession::Act DefineSession::capture_(svc::EvdevCode code, Clock::time_point now) {
    const JoyMapPrompt& p = asked_();
    switch (p.kind) {
        case PromptKind::Button:
            if (blob_.duplicate_in(
                    p.word,
                    code,
                    pass_ == Pass::System ? MapScope::System : MapScope::Core
                ))
                return Act::None;
            store_button_(p.word, code);
            break;
        case PromptKind::Alt:
            blob_.store_half(p.word, WordHalf::Alternative, code);
            break;
        case PromptKind::Axis:
        case PromptKind::Menu:
        case PromptKind::DpadTest:
        case PromptKind::StickTest:
            return Act::None;
    }
    return advance_(now);
}

DefineSession::Act DefineSession::capture_axis_(const CaptureFrame& f, Clock::time_point now) {
    bool deflected = false;
    std::optional<svc::EvdevCode> found{};
    for (const std::optional<app::input::FrameAxis>& listed : f.listed_axes()) {
        const app::input::FrameAxis& a = *listed;
        if (!a.level.past(kDeflected))
            continue;
        deflected = true;
        if (!found && !axis_taken_(a.code))
            found = a.code;
    }
    if (need_centre_) {
        need_centre_ = deflected;
        return Act::None;
    }
    if (!found)
        return Act::None;
    blob_.store_axis(asked_().word, *found);
    need_centre_ = true;
    return advance_(now);
}

DefineSession::Act DefineSession::capture_menu_(
    const CaptureFrame& f,
    bool made,
    Clock::time_point now
) {
    if (made) {
        const svc::EvdevCode code = f.last_press;
        if (chord_[0].is_unset()) {
            chord_[0] = code;
        } else if (chord_[1].is_unset() && code != chord_[0]) {
            chord_[1] = code;
        }
        return Act::Redescribe;
    }

    if (chord_[0].is_unset() || f.holds(chord_[0]) || f.holds(chord_[1]))
        return Act::None;
    blob_.store_menu(chord_);
    return advance_(now);
}

DefineSession::Act DefineSession::answer_face_(svc::EvdevCode code) {
    if (code == svc::EvdevCode{BTN_EAST})
        return answer_swap(svc::MenuConfirm::East);
    if (code == svc::EvdevCode{BTN_SOUTH})
        return answer_swap(svc::MenuConfirm::South);
    return Act::None;
}

bool DefineSession::axis_taken_(svc::EvdevCode axis) const noexcept {
    const PromptAt upto = std::min(cur_, end_at_());
    for (PromptAt i{}; i < upto; i += PromptCount{1}) {
        const JoyMapPrompt& p = infra::at_index(prompts_, i);
        if (p.kind == PromptKind::Axis && blob_.code(p.word) == axis)
            return true;
    }
    return false;
}

void DefineSession::store_button_(BlobWord word, svc::EvdevCode code) noexcept {
    if (pass_ == Pass::System) {
        blob_.store(word, code);
        return;
    }
    blob_.store_half(word, WordHalf::Primary, code);
    blob_.store_half(word, WordHalf::Alternative, svc::EvdevCode{});
}

void DefineSession::clear_button_(BlobWord word) noexcept {
    if (pass_ == Pass::System) {
        blob_.clear(word);
        return;
    }
    store_button_(word, svc::EvdevCode{});
}

void DefineSession::clear_prompt_(const JoyMapPrompt& p) noexcept {
    switch (p.kind) {
        case PromptKind::Button:
            clear_button_(p.word);
            break;
        case PromptKind::Axis:
            blob_.clear(p.word);
            break;
        case PromptKind::Alt:
            blob_.store_half(p.word, WordHalf::Alternative, svc::EvdevCode{});
            break;
        case PromptKind::Menu:
            blob_.clear_menu();
            break;
        case PromptKind::DpadTest:
        case PromptKind::StickTest:
            break;
    }
}

DefineSession::PromptAt DefineSession::end_at_() const noexcept {
    return infra::affine::end_of<PromptAt>(PromptCount{prompts_.size()});
}

const JoyMapPrompt& DefineSession::asked_() const noexcept {
    return infra::at_index(prompts_, cur_);
}

DefineSession::Act DefineSession::advance_(Clock::time_point now) {
    cur_ += PromptCount{1};
    chord_ = {};
    pending_.reset();
    last_step_ = now;
    if (asking_())
        return Act::Redescribe;
    return end_();
}

DefineSession::Act DefineSession::end_() {
    menu_down_.reset();
    if (pass_ == Pass::System) {
        phase_ = Phase::Swap;
        return Act::Redescribe;
    }

    if (pass_ == Pass::Core) {
        phase_ = Phase::AskAlt;
        return Act::Store;
    }
    phase_ = Phase::Done;
    return Act::Save;
}

void DefineSession::restart_(Clock::time_point now) noexcept {
    cur_ = PromptAt{};
    phase_ = Phase::Prompt;
    forget_presses_();
    need_centre_ = false;
    swap_.reset();
    last_step_ = now;
}

void DefineSession::forget_presses_() noexcept {
    menu_down_.reset();
    pending_.reset();
    chord_ = {};
}

PadPart DefineSession::part_of_(svc::EvdevCode code) const noexcept {
    const BlobWord end = pass_ == Pass::System ? JoyMapBlob::kSegment : kDirectionsEnd;
    for (BlobWord w{}; w < end; w = w.next()) {
        if (blob_.code(w) == code)
            return word_part(pass_, w);
    }
    if (is_menu_key_(code))
        return PadPart::Menu;
    return input_code_part(code);
}

}
