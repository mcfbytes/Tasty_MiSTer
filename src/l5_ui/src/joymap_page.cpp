// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/joymap_page.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "app/identity_latch.h"
#include "app/hd/page_description.h"
#include "app/recents/ui_write_lane.h"
#include "app/recents/verdict_sinks.h"
#include "infra/endian.h"
#include "os/clock.h"
#include "svc/input/button_map.h"
#include "svc/input/device_identity.h"
#include "svc/input/map_store.h"
#include "ui/draw_classic.h"
#include "ui/engine_map_docs.h"
#include "ui/navigator.h"
#include "ui/osd_renderer.h"
#include "ui/key_decoder.h"
#include "ui/page_context.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kWordNames[12] = {
    "RIGHT",
    "LEFT",
    "DOWN",
    "UP",
    "BUTTON A",
    "BUTTON B",
    "BUTTON X",
    "BUTTON Y",
    "BUTTON L",
    "BUTTON R",
    "SELECT",
    "START"
};

constexpr std::string_view kMenuOk = "Menu: OK";
constexpr std::string_view kMenuBack = "Menu: Back";

constexpr std::array<std::string_view, 6> kTests{
    "    DPAD test: Press RIGHT",
    "    DPAD test: Press DOWN",
    "   Stick 1 Test: Tilt RIGHT",
    "   Stick 1 Test: Tilt DOWN",
    "   Stick 2 Test: Tilt RIGHT",
    "   Stick 2 Test: Tilt DOWN"
};
constexpr std::size_t kDpadRightTest = 0;
constexpr std::size_t kDpadDownTest = 1;
constexpr std::size_t kFirstStickTest = 2;
constexpr std::size_t kFirstButton = kTests.size();
constexpr std::array<std::string_view, 8>
    kShortNames{"A", "B", "X", "Y", "L", "R", "Select", "Start"};

constexpr std::array<std::string_view, 8> kMouseNames{
    "Mouse Move RIGHT",
    "Mouse Move LEFT",
    "Mouse Move DOWN",
    "Mouse Move UP",
    "Mouse Btn Left",
    "Mouse Btn Right",
    "Mouse Btn Middle",
    "Mouse Emu/Sniper"
};
constexpr std::string_view kMenuName = "MENU";
constexpr std::string_view kStickXName = "    Stick 1: Tilt RIGHT";
constexpr std::string_view kStickYName = "    Stick 1: Tilt DOWN";

constexpr std::chrono::milliseconds kCancelHold{1000};

constexpr std::size_t kDpad = 4;
constexpr std::size_t kMaxNames = 28;
static_assert(kDpad + kMaxNames <= JoyMapBlob::kWords, "every prompt's word is a blob word");

static_assert(kFullOsdRows <= kMaxPageRowCount, "the classic rows must fit the walk's row table");

constexpr int kPromptColumns = 30;

constexpr proto::OsdRow kPromptRow{3};
constexpr proto::OsdRow kStatusRow{4};
constexpr proto::OsdRow kComboRow{12};
constexpr proto::OsdRow kIdRow{5};
constexpr proto::OsdRow kSkipRow{7};
constexpr proto::OsdRow kCancelRow{8};
constexpr proto::OsdRow kFinishRow{9};
constexpr proto::OsdRow kClearRow{10};

constexpr RowIndex kNo{0};
constexpr RowCount kAnswers{2};
constexpr proto::OsdRow kNoRow{8};
constexpr proto::OsdRow kYesRow{9};

std::string_view question_text(proto::OsdRow at) noexcept {
    constexpr proto::OsdRow kFirstLine{6};
    constexpr proto::OsdRow kSecondLine{7};
    if (at == kFirstLine)
        return "    Do you want to setup";
    if (at == kSecondLine)
        return "    alternative buttons?";
    if (at == kNoRow)
        return "           No";
    if (at == kYesRow)
        return "           Yes";
    return {};
}

bool is_clear_key(proto::KeyCode raw) noexcept {
    const svc::EvdevCode key = svc::EvdevCode::of(raw);
    return key == svc::EvdevCode{KEY_F12} || key == svc::EvdevCode{KEY_HOMEPAGE};
}

constexpr svc::EvdevCode kAxisEntry{2};

static_assert(
    kMaxNames * decltype(JoyMapPrompt::name)::kCapacity + (kMaxNames - 1)
    <= app::SessionIdentity::kJNamesCap - 1
);

JoyMapPrompt prompt_of(BlobWord word, std::string_view name, PromptKind kind) {
    JoyMapPrompt p{};
    p.word = word;
    (void)p.name.assign(name);
    p.kind = kind;
    return p;
}

std::vector<JoyMapPrompt> menu_core_prompts() {
    std::vector<JoyMapPrompt> out;
    for (std::size_t i = 0; i < kTests.size(); ++i) {
        out.push_back(prompt_of(
            BlobWord{},
            kTests[i],
            i < kFirstStickTest ? PromptKind::DpadTest : PromptKind::StickTest
        ));
    }
    std::size_t named = 0;
    for (JoyMapPrompt& p : build_joymap_prompts(MapScope::System, {})) {
        if (p.word == JoyMapBlob::kCntOk) {
            BlobWord mouse = JoyMapBlob::kMouseRight;
            for (const std::string_view name : kMouseNames) {
                out.push_back(prompt_of(mouse, name, PromptKind::Button));
                mouse = mouse.next();
            }
            out.push_back(prompt_of(JoyMapBlob::kMenuButton, kMenuName, PromptKind::Menu));
        }
        if (out.size() >= kFirstButton + kDpad && named < kShortNames.size())
            (void)p.name.assign(kShortNames[named++]);
        out.push_back(p);
    }
    out.push_back(prompt_of(JoyMapBlob::kStickX, kStickXName, PromptKind::Axis));
    out.push_back(prompt_of(JoyMapBlob::kStickY, kStickYName, PromptKind::Axis));
    return out;
}

bool draws_itself(PromptKind kind) noexcept {
    return kind == PromptKind::DpadTest
        || kind == PromptKind::StickTest
        || kind == PromptKind::Axis;
}

bool is_test(PromptKind kind) noexcept {
    return kind == PromptKind::DpadTest || kind == PromptKind::StickTest;
}

std::string_view unindented(std::string_view text) noexcept {
    while (!text.empty() && text.front() == ' ')
        text.remove_prefix(1);
    return text;
}

}

std::vector<JoyMapPrompt> build_joymap_prompts(MapScope scope, std::string_view j_names) {
    std::vector<JoyMapPrompt> out;
    const auto add = [&out](BlobWord word, std::string_view name) {
        JoyMapPrompt p{};
        p.word = word;
        (void)p.name.assign(name);
        out.push_back(p);
    };

    BlobWord word{};
    if (scope == MapScope::System) {
        for (const std::string_view name : kWordNames) {
            add(word, name);
            word = word.next();
        }
        add(JoyMapBlob::kCntOk, kMenuOk);
        add(JoyMapBlob::kCntEsc, kMenuBack);
        return out;
    }
    for (std::size_t w = 0; w < kDpad; ++w) {
        add(word, kWordNames[w]);
        word = word.next();
    }
    const BlobWord first_button = word;

    std::size_t count = 0;
    std::size_t begin = 0;
    while (count < kMaxNames && begin < j_names.size()) {
        const std::size_t comma = j_names.find(',', begin);
        const std::size_t end = comma == std::string_view::npos ? j_names.size() : comma;
        const std::string_view field = j_names.substr(begin, end - begin);
        if (field.empty())
            break;
        add(word, field);
        word = word.next();
        ++count;
        if (comma == std::string_view::npos)
            break;
        begin = comma + 1;
    }

    if (count == 0) {
        constexpr std::size_t kGenericButtons = 4;
        word = first_button;
        for (std::size_t w = kDpad; w < kDpad + kGenericButtons; ++w) {
            add(word, kWordNames[w]);
            word = word.next();
        }
    }
    return out;
}

std::vector<JoyMapPrompt> asked_core_prompts(std::string_view j_names) {
    std::vector<JoyMapPrompt> out = build_joymap_prompts(MapScope::Core, j_names);
    std::erase_if(out, [](const JoyMapPrompt& p) { return p.text() == "-"; });
    return out;
}

JoyMapPage::JoyMapPage(Spec spec)
    : spec_(static_cast<Spec&&>(spec)),
      scope_(spec_.front_end || spec_.core.empty() ? MapScope::System : MapScope::Core) {
    TASTY_SEAT_BODY(JoyMapPage);
    offers_alt_ = scope_ == MapScope::Core;
    prompts_ = scope_ == MapScope::System ? menu_core_prompts() : asked_core_prompts(spec_.j_names);
    wizard_.begin(svc::input::DeviceIdentity{}, svc::input::MapKind::Joystick);
    if (!spec_.ends || prompts_.empty()) {
        done_ = true;
        refusals_.add();
        return;
    }

    token_ = spec_.ends->arm.sample().value.token;
    arm_next();
}

JoyMapPage::~JoyMapPage() {
    disarm();
}

void JoyMapPage::arm_next() {
    menu_down_.reset();
    canceling_ = false;
    token_ = token_.next();
    spec_.ends->arm.publish(
        app::input::CaptureArm{.token = token_, .armed = true, .mode = arm_mode_()}
    );
    armed_ = true;
    spec_.ends->input_ctrl.kick();
}

app::input::CaptureMode JoyMapPage::arm_mode_() const noexcept {
    if (draws_itself(prompts_[cur_].kind))
        return app::input::CaptureMode::OneHit;
    return scope_ == MapScope::System ? app::input::CaptureMode::Define
                                      : app::input::CaptureMode::DefineCore;
}

void JoyMapPage::disarm() {
    if (!spec_.ends || !armed_)
        return;
    spec_.ends->arm.publish(app::input::CaptureArm{.token = token_, .armed = false});
    armed_ = false;
    spec_.ends->input_ctrl.kick();
}

void JoyMapBlob::store(BlobWord word, svc::EvdevCode code) noexcept {
    std::uint32_t& menu = infra::at_index(blob_, kMenuFuncWord);
    if (word == kCntOk) {
        menu = svc::input::packed_word(svc::input::PackedKeys::lone(code));
    } else if (word == kCntEsc) {
        svc::input::PackedKeys pair = svc::input::packed_keys_of(menu);
        pair.hi = pair.hi.or_bits(code);
        menu = svc::input::packed_word(pair);
    } else if (word.indexes(blob_)) {
        infra::at_index(blob_, word) = svc::input::packed_word(svc::input::PackedKeys::lone(code));
    }
}

svc::EvdevCode JoyMapBlob::code(BlobWord word) const noexcept {
    const svc::input::PackedKeys menu = svc::input::packed_keys_of(
        infra::at_index(blob_, kMenuFuncWord)
    );
    if (word == kCntOk)
        return menu.lo;
    if (word == kCntEsc)
        return menu.hi;
    if (word.indexes(blob_))
        return svc::input::packed_keys_of(infra::at_index(blob_, word)).lo;
    return svc::EvdevCode{};
}

bool JoyMapBlob::duplicate_in(BlobWord word, svc::EvdevCode code, MapScope scope) const noexcept {
    if (scope == MapScope::Core)
        return half_holds_before(word, WordHalf::Primary, code);
    if (word >= kCntOk)
        return false;
    const BlobWord from = word >= kSegment ? kSegment : BlobWord{};
    for (BlobWord w = from; w < word && w.indexes(blob_); w = w.next()) {
        if (svc::input::packed_keys_of(infra::at_index(blob_, w))
            == svc::input::PackedKeys::lone(code))
            return true;
    }
    return false;
}

svc::EvdevCode JoyMapBlob::half(BlobWord word, WordHalf which) const noexcept {
    if (!word.indexes(blob_))
        return svc::EvdevCode{};
    const svc::input::PackedKeys pair = svc::input::packed_keys_of(infra::at_index(blob_, word));
    return which == WordHalf::Primary ? pair.lo : pair.hi;
}

void JoyMapBlob::store_half(BlobWord word, WordHalf which, svc::EvdevCode code) noexcept {
    if (!word.indexes(blob_))
        return;
    std::uint32_t& w = infra::at_index(blob_, word);
    svc::input::PackedKeys pair = svc::input::packed_keys_of(w);
    (which == WordHalf::Primary ? pair.lo : pair.hi) = code;
    w = svc::input::packed_word(pair);
}

void JoyMapBlob::clear_half(WordHalf which) noexcept {
    for (BlobWord w{}; w.indexes(blob_); w = w.next())
        store_half(w, which, svc::EvdevCode{});
}

bool JoyMapBlob::half_holds_before(
    BlobWord word,
    WordHalf which,
    svc::EvdevCode code
) const noexcept {
    for (BlobWord w{}; w < word && w.indexes(blob_); w = w.next())
        if (half(w, which) == code)
            return true;
    return false;
}

JoyMapBlob JoyMapBlob::of(std::span<const std::uint32_t> words) noexcept {
    JoyMapBlob out{};
    std::copy_n(words.begin(), std::min(words.size(), kWords), out.blob_.begin());
    return out;
}

bool JoyMapBlob::holds(BlobWord word) const noexcept {
    return word.indexes(blob_) && infra::at_index(blob_, word) != 0u;
}

void JoyMapBlob::store_axis(BlobWord word, svc::EvdevCode axis) noexcept {
    if (!word.indexes(blob_))
        return;
    const svc::input::PackedKeys entry{axis, kAxisEntry};
    infra::at_index(blob_, word) = svc::input::packed_word(entry);
}

void JoyMapBlob::store_mouse_axis(BlobWord word) noexcept {
    struct Pair {
        BlobWord max;
        BlobWord min;
        BlobWord axis;
    };

    constexpr Pair kPairs[] = {{kMouseRight, kMouseLeft, kMouseX}, {kMouseDown, kMouseUp, kMouseY}};
    for (const Pair& p : kPairs) {
        if (word != p.min)
            continue;
        const std::optional<svc::EvdevCode> axis = code(p.min).emu_axis();
        if (axis && code(p.min) == axis->key_emu_min() && code(p.max) == axis->key_emu_max())
            store_axis(p.axis, *axis);
    }
}

void JoyMapBlob::clear_test_axes() noexcept {
    for (BlobWord w = kTestAxes; w < kStickX; w = w.next())
        infra::at_index(blob_, w) = 0u;
}

JoyMapBlob JoyMapBlob::test_axes_only() const noexcept {
    JoyMapBlob out{};
    for (BlobWord w = kTestAxes; w < kStickX; w = w.next())
        infra::at_index(out.blob_, w) = infra::at_index(blob_, w);
    return out;
}

void JoyMapBlob::store_menu(MenuPair pair) noexcept {
    const auto [ok, esc] = pair;
    infra::at_index(blob_, kCntOk) = svc::input::packed_word(svc::input::PackedKeys::lone(ok));
    infra::at_index(blob_, kCntEsc) = svc::input::packed_word(
        svc::input::PackedKeys::lone(esc.is_unset() ? ok : esc)
    );
}

void JoyMapBlob::clear_menu() noexcept {
    infra::at_index(blob_, kCntOk) = svc::input::packed_word(svc::input::PackedKeys{});
    infra::at_index(blob_, kCntEsc) = svc::input::packed_word(svc::input::PackedKeys{});
}

JoyMapBlob::MenuPair JoyMapBlob::menu() const noexcept {
    return {
        svc::input::packed_keys_of(infra::at_index(blob_, kCntOk)).lo,
        svc::input::packed_keys_of(infra::at_index(blob_, kCntEsc)).lo
    };
}

void JoyMapBlob::clear(BlobWord word) noexcept {
    std::uint32_t& menu_word = infra::at_index(blob_, kMenuFuncWord);
    svc::input::PackedKeys pair = svc::input::packed_keys_of(menu_word);
    if (word == kCntOk) {
        pair.lo = svc::EvdevCode{};
        menu_word = svc::input::packed_word(pair);
    } else if (word == kCntEsc) {
        pair.hi = svc::EvdevCode{};
        menu_word = svc::input::packed_word(pair);
    } else if (word.indexes(blob_)) {
        infra::at_index(blob_, word) = svc::input::packed_word(svc::input::PackedKeys{});
    }
}

void JoyMapPage::record(const JoyMapPrompt& p, const app::input::CaptureHit& hit) {
    if (scope_ == MapScope::Core) {

        if (cur_ == 0)
            blob_.clear_half(half_);
        blob_.store_half(p.word, half_, hit.code);
        return;
    }

    if (cur_ == kFirstButton)
        blob_ = blob_.test_axes_only();
    blob_.store(p.word, hit.code);
    if (hit.is_axis_end())
        blob_.store_mouse_axis(p.word);
}

std::optional<svc::EvdevCode> JoyMapPage::captured_code(std::size_t i) const noexcept {
    if (i >= prompts_.size())
        return std::nullopt;
    const JoyMapPrompt& p = prompts_[i];
    if (p.kind == PromptKind::Axis)
        return blob_.holds(p.word) ? std::optional{blob_.code(p.word)} : std::nullopt;
    const svc::EvdevCode code = p.kind == PromptKind::Menu ? blob_.menu()[0]
        : scope_ == MapScope::Core                         ? blob_.half(p.word, half_)
                                                           : blob_.code(p.word);
    return code.is_unset() ? std::nullopt : std::optional{code};
}

bool JoyMapPage::taken_(const JoyMapPrompt& p, svc::EvdevCode code) const {
    if (scope_ == MapScope::Core)
        return blob_.half_holds_before(p.word, half_, code);
    return blob_.duplicate_in(p.word, code, scope_);
}

bool JoyMapPage::testing_() const noexcept {
    return !done_ && cur_ < prompts_.size() && is_test(prompts_[cur_].kind);
}

bool JoyMapPage::lock_to_(const app::input::CaptureHit& hit, const PageContext& ctx) {
    if (!lock_) {
        lock_ = hit;
        wizard_.on_device(hit.identity());

        if (testing_()) {
            blob_ = load_joymap(hit, {}, ctx.files).value_or(JoyMapBlob{});
            blob_.clear_test_axes();
        }
        return true;
    }
    if (hit.device_ordinal == lock_->device_ordinal && hit.id.view() == lock_->id.view())
        return true;
    arm_next();
    return false;
}

Transition JoyMapPage::go_to_(std::size_t next) {
    cur_ = next;
    if (cur_ >= prompts_.size())
        return end_pass_();
    if (lock_)
        rebegin();
    arm_next();
    return Transition{};
}

Transition JoyMapPage::end_pass_() {
    if (!offers_alt_)
        return finish(true);
    disarm();
    menu_down_.reset();
    store_();
    alt_answer_ = kNo;
    return Transition{};
}

Transition JoyMapPage::answer_alt_(const UiEvent& ev) {
    const bool select = ev.buttons.intersects({UiEvent::Select});
    if (ev.buttons.intersects({UiEvent::Menu}) || (select && *alt_answer_ == kNo)) {
        alt_answer_.reset();
        done_ = true;
        return Transition::pop();
    }
    if (!select)
        return Transition{};
    alt_answer_.reset();
    offers_alt_ = false;
    half_ = WordHalf::Alternative;
    return go_to_(0);
}

void JoyMapPage::clear_all_() {
    blob_ = JoyMapBlob{};
    offers_alt_ = true;
    clearing_ = true;
    (void)go_to_(0);
}

MenuMask JoyMapPage::mask() const {
    TASTY_SEAT_BODY(JoyMapPage);
    return alt_answer_ ? dense_mask(kAnswers) : MenuMask{};
}

Transition JoyMapPage::skip_() {
    if (scope_ == MapScope::Core && cur_ > 0)
        blob_.store_half(prompts_[cur_].word, half_, svc::EvdevCode{});
    std::size_t next = cur_ + 1;
    if (testing_() && next < kFirstButton && next % 2 != 0)
        ++next;
    return go_to_(next);
}

bool JoyMapPage::test_axis_found_(svc::EvdevCode axis) const noexcept {
    for (BlobWord w = JoyMapBlob::kTestAxes; w < next_test_axis_; w = w.next())
        if (blob_.code(w) == axis)
            return true;
    return false;
}

Transition JoyMapPage::test_(const app::input::CaptureHit& hit, const PageContext& ctx) {
    using Source = app::input::CaptureSource;
    const std::optional<svc::EvdevCode> axis = hit.code.emu_axis();
    const bool positive = axis && hit.code == axis->key_emu_max();
    const bool tilt = hit.source == Source::Stick && positive && !test_axis_found_(*axis);
    const bool digital_dpad = cur_ == kDpadRightTest
        && (hit.source == Source::Button || (hit.source == Source::Hat && positive));

    const bool picks = prompts_[cur_].kind == PromptKind::StickTest
        && axis
        && hit.source != Source::Paddle;
    if (!tilt && !digital_dpad && !(picks && !lock_)) {
        arm_next();
        return Transition{};
    }
    if (!lock_to_(hit, ctx))
        return Transition{};
    if (digital_dpad)
        return go_to_(kFirstStickTest);
    if (!tilt)
        return go_to_(cur_);
    blob_.store_axis(next_test_axis_, *axis);
    next_test_axis_ = next_test_axis_.next();
    if (cur_ == kDpadRightTest)
        return go_to_(kDpadDownTest);
    if (cur_ == kDpadDownTest)
        return go_to_(kFirstStickTest);
    return go_to_(next_test_axis_ == JoyMapBlob::kStickX ? kFirstButton : cur_ + 1);
}

Transition JoyMapPage::axis_(const app::input::CaptureHit& hit, const PageContext& ctx) {
    const std::optional<svc::EvdevCode> axis = hit.code.emu_axis();
    const BlobWord word = prompts_[cur_].word;
    const bool tilt = hit.source == app::input::CaptureSource::Stick
        && axis
        && hit.code == axis->key_emu_max()
        && (word == JoyMapBlob::kStickX || blob_.code(JoyMapBlob::kStickX) != *axis);
    if (!tilt) {
        arm_next();
        return Transition{};
    }
    if (!lock_to_(hit, ctx))
        return Transition{};
    blob_.store_axis(word, *axis);
    return go_to_(cur_ + 1);
}

Transition JoyMapPage::on_menu_(const app::input::CaptureHit& hit, const PageContext& ctx) {
    if (hit.kind == app::input::CaptureKind::MenuDown) {
        if (ctx.clock)
            menu_down_ = ctx.clock->now();
        return Transition{};
    }
    const bool held = menu_down_ && ctx.clock && ctx.clock->now() - *menu_down_ >= kCancelHold;
    menu_down_.reset();
    canceling_ = false;
    return held ? finish(false) : skip_();
}

Transition JoyMapPage::finish(bool save) {
    disarm();
    done_ = true;
    if (!save) {
        wizard_.cancel();
        return Transition::pop();
    }
    store_();
    return Transition::pop();
}

bool JoyMapPage::mapping_core_pad_() const noexcept {
    return scope_ == MapScope::Core && lock_ && !done_ && !alt_answer_;
}

bool JoyMapPage::take_user_hold(UserHold hold) {
    TASTY_SEAT_BODY(JoyMapPage);
    if (hold == UserHold::Began) {
        if (reset_ != Reset::None || !mapping_core_pad_())
            return false;
        reset_ = Reset::Held;
        return true;
    }
    if (reset_ != Reset::Held)
        return false;
    disarm();
    wizard_.cancel();
    if (!spec_.writes || !forget_joymap(*lock_, spec_.core, *spec_.writes))
        refusals_.add();
    reset_ = Reset::Done;
    return true;
}

void JoyMapPage::store_() {
    if (!lock_)
        return;
    const std::string_view core = scope_ == MapScope::System ? std::string_view{}
                                                             : std::string_view{spec_.core};
    if (spec_.writes && persist_joymap(*lock_, core, blob_.words(), *spec_.writes)) {
        saved_ = true;
    } else {
        refusals_.add();
    }
}

Transition JoyMapPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(JoyMapPage);
    if (done_) {
        if (ev.buttons.intersects({UiEvent::Select | UiEvent::Menu})) {
            return Transition::pop();
        }
        return Transition{};
    }
    if (reset_ != Reset::None)
        return Transition{};
    if (alt_answer_)
        return answer_alt_(ev);

    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_SPACE})) {
        return lock_ || testing_() ? skip_() : Transition{};
    }
    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_ALTERASE})) {
        return lock_ ? skip_() : Transition{};
    }

    if (is_clear_key(ev.raw)) {
        if (!ev.raw.is_release()) {
            clear_key_down_ = true;
            if (lock_ && scope_ == MapScope::Core)
                clear_all_();
            return Transition{};
        }
        if (std::exchange(clear_key_down_, false) && lock_) {
            clearing_ = false;
            return Transition{};
        }
    }

    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_ENTER})
        || KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_KPENTER})) {

        if (offers_alt_ && lock_ && lock_->vid.is_odd() && lock_->pid.is_odd())
            return end_pass_();
        return finish(lock_.has_value());
    }
    if (ev.buttons.intersects({UiEvent::Menu}))
        return finish(false);
    return Transition{};
}

Transition JoyMapPage::on_tick(PageContext& ctx) {
    TASTY_SEAT_BODY(JoyMapPage);

    if (reset_ != Reset::None)
        return reset_ == Reset::Done ? Transition::pop() : Transition{};
    if (done_ || alt_answer_ || !spec_.ends)
        return Transition{};
    if (menu_down_ && ctx.clock && ctx.clock->now() - *menu_down_ >= kCancelHold)
        canceling_ = true;
    app::input::CaptureHit hit{};
    if (!hit_reader_.take_if_changed(spec_.ends->hit, hit))
        return Transition{};
    if (hit.token != token_)
        return Transition{};
    clearing_ = false;
    if (hit.kind != app::input::CaptureKind::Press)
        return on_menu_(hit, ctx);
    switch (prompts_[cur_].kind) {
        case PromptKind::DpadTest:
        case PromptKind::StickTest:
            return test_(hit, ctx);
        case PromptKind::Axis:
            return axis_(hit, ctx);
        case PromptKind::Menu:
            if (!lock_to_(hit, ctx))
                return Transition{};
            blob_.store_menu({hit.code, hit.second});
            return go_to_(cur_ + 1);
        case PromptKind::Button:
        case PromptKind::Alt:
            break;
    }
    if (!lock_to_(hit, ctx))
        return Transition{};
    if (taken_(prompts_[cur_], hit.code)) {
        arm_next();
        return Transition{};
    }
    wizard_.on_button(hit.code);

    if (!wizard_advance_into(svc::input::MappingWizard::Step::Confirm)
        || !wizard_advance_into(svc::input::MappingWizard::Step::Persist)) {
        refusals_.add();
        rebegin();
        arm_next();
        return Transition{};
    }
    record(prompts_[cur_], hit);
    return go_to_(cur_ + 1);
}

bool JoyMapPage::wizard_advance_into(svc::input::MappingWizard::Step want) {
    const auto step = wizard_.advance();
    return step && *step == want;
}

void JoyMapPage::rebegin() {
    wizard_.begin(lock_->identity(), svc::input::MapKind::Joystick);
}

template <class Visit>
void JoyMapPage::for_each_row(Visit&& visit) const {

    constexpr std::ptrdiff_t kRoom = static_cast<std::ptrdiff_t>(kClassicRowCap) - 1;
    std::array<char, kClassicRowCap> s{};
    if (alt_answer_) {
        for (const RowIndex r : rows(kFullOsdRows)) {
            const proto::OsdRow at = osd_row_at(r.before());
            const bool answer = at == kNoRow || at == kYesRow;
            visit(r, question_text(at), answer ? RowRole::Choice : RowRole::Line);
        }
        return;
    }
    const bool resetting = reset_ != Reset::None;
    const bool asking = !done_ && !resetting && !canceling_ && !clearing_ && cur_ < prompts_.size();
    if (asking && draws_itself(prompts_[cur_].kind)) {
        const auto out = std::format_to_n(s.data(), kRoom, "{}", prompts_[cur_].text());
        *out.out = '\0';
    } else if (asking) {

        const std::string_view name = prompts_[cur_].text();
        constexpr std::string_view kPrompt = "Press: ";
        int pad = (kPromptColumns
                   - (static_cast<int>(name.size()) + static_cast<int>(kPrompt.size())))
            / 2;
        if (pad < 0)
            pad = 0;
        const auto out = std::format_to_n(
            s.data(),
            kRoom,
            "{:>{}}Press: {}",
            std::string_view{},
            pad,
            name
        );
        *out.out = '\0';
    }
    const bool combo = asking && prompts_[cur_].kind == PromptKind::Menu;
    const bool core = scope_ == MapScope::Core;
    std::string_view skip{};
    if (lock_)
        skip = core ? "    User/Menu \x16 Undefine" : "   User/Space \x16 Undefine";
    else if (testing_())
        skip = "   Space/User \x16 Skip";
    std::string_view status{};
    if (resetting)
        status = kUserHoldResetText;
    else if (clearing_)
        status = "          Clearing";
    else if (canceling_)
        status = "          Canceling";
    std::array<char, kClassicRowCap> idrow{};
    if (lock_ && status.empty()) {
        const auto out = std::format_to_n(
            idrow.data(),
            kRoom,
            "   Joystick ID: {:0>4}:{:0>4}",
            lock_->vid.text().c_str(),
            lock_->pid.text().c_str()
        );
        *out.out = '\0';
    }
    for (const RowIndex r : rows(kFullOsdRows)) {
        const proto::OsdRow at = osd_row_at(r.before());
        if (at == kPromptRow) {
            visit(r, std::string_view{s.data()}, RowRole::Line);
        } else if (at == kStatusRow) {
            visit(r, status, RowRole::Line);
        } else if (at == kIdRow) {
            visit(r, std::string_view{idrow.data()}, RowRole::Line);
        } else if (at == kComboRow) {
            visit(r, std::string_view{combo ? "   (can use 2-button combo)" : ""}, RowRole::Line);
        } else if (at == kSkipRow) {
            visit(r, skip, RowRole::Legend);
        } else if (at == kCancelRow) {
            visit(
                r,
                std::string_view{core ? "    Menu-hold \x16 Cancel" : "          Esc \x16 Cancel"},
                RowRole::Legend
            );
        } else if (at == kFinishRow) {
            visit(r, std::string_view{"        Enter \x16 Finish"}, RowRole::Legend);
        } else if (at == kClearRow) {
            visit(
                r,
                std::string_view{core && lock_ ? "          F12 \x16 Clear all" : ""},
                RowRole::Legend
            );
        } else {
            visit(r, std::string_view{}, RowRole::Line);
        }
    }
}

bool JoyMapPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(JoyMapPage);
    (void)out.page.title.assign("Define buttons");
    out.title_arrow = OsdRenderer::kArrowNone;

    struct Drawn {
        RowIndex row;
        std::string text;
        RowRole role;
    };

    std::vector<Drawn> drawn;
    for_each_row([&](RowIndex row, std::string_view text, RowRole role) {
        drawn.push_back(Drawn{row, std::string{text}, role});
    });

    const auto selected = [&](const Drawn& row) {
        return row.role == RowRole::Choice
            && osd_row_at(row.row.before()) == (*alt_answer_ == kNo ? kNoRow : kYesRow);
    };

    std::string legend;
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        const Drawn& row = drawn[i];
        const bool legend_row = row.role == RowRole::Legend && !row.text.empty();
        if (legend_row) {

            std::string_view text{row.text};
            while (!text.empty() && text.front() == ' ')
                text.remove_prefix(1);
            constexpr std::string_view kArrow = " \x16 ";
            const std::size_t arrow = text.find(kArrow);
            std::string item{legend.empty() ? "" : "   "};
            item += text.substr(0, arrow);
            if (arrow != std::string_view::npos) {
                item += ' ';
                item += text.substr(arrow + kArrow.size());
            }

            constexpr std::size_t
                kRoomForKeys = decltype(app::hd::PageDescription::footer)::kCapacity;
            if (legend.size() + item.size() <= kRoomForKeys)
                legend += item;
        }
        PageRow pr;
        pr.has_hd = false;
        pr.legend = legend_row;
        pr.classic = classic_row(
            osd_row_at(row.row.before()),
            row.text,
            {.inverted = selected(row), .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(pr))
            return true;
    }

    RowCount hd_total{};
    const RowCount hd_cap = std::min(
        kMaxPageRowCount,
        out.count() + RowCount::truncating(app::hd::PageDescription::kMaxRows)
    );
    for (const Drawn& row : drawn) {
        const std::string_view text = unindented(row.text);
        if (text.empty() || row.role == RowRole::Legend)
            continue;
        hd_total += kOneRow;
        if (out.count() >= hd_cap)
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd.kind = row.role == RowRole::Choice ? app::hd::PageDescription::RowKind::Action
                                                : app::hd::PageDescription::RowKind::Text;
        r.hd.selected = selected(row);
        (void)r.hd.label.assign(text);
        (void)out.push(r);
    }

    const std::size_t captured = alt_answer_ ? 0 : std::min(cur_, prompts_.size());
    for (std::size_t i = captured; i-- > 0;) {
        if (is_test(prompts_[i].kind))
            continue;
        hd_total += kOneRow;
        if (out.count() >= hd_cap)
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd.kind = app::hd::PageDescription::RowKind::Text;
        (void)r.hd.label.assign(unindented(prompts_[i].text()));
        const std::optional<svc::EvdevCode> code = captured_code(i);
        if (!code) {
            (void)r.hd.value.assign("skipped");
        } else {
            (void)r.hd.value.assign("0x");
            (void)r.hd.value.append(code->text().c_str());
        }
        (void)out.push(r);
    }

    out.page.first = RowIndex{};
    out.page.total = hd_total;
    (void)out.page.footer.assign(legend);
    return true;
}

bool persist_joymap(
    const app::input::CaptureHit& lock,
    std::string_view core,
    std::span<const std::uint32_t> words,
    app::recents::UiWriteLane& writes
) {

    if (lock.id_clipped)
        return false;
    svc::input::ButtonMap map;
    map.kind = svc::input::MapKind::Joystick;
    map.blob.resize(words.size() * sizeof(std::uint32_t));
    infra::store_le_run<std::uint32_t>(words, std::span<std::byte>{map.blob});
    const auto encoded = svc::input::MapStore::encode(core, lock.identity(), map, lock.mod);

    return encoded
        && writes.arm(
            app::recents::UiWriteLane::Target{.rel = encoded->rel, .retire = encoded->retire},
            encoded->bytes,
            app::recents::VerdictSink::Maps
        );
}

std::optional<JoyMapBlob> load_joymap(
    const app::input::CaptureHit& lock,
    std::string_view core,
    const svc::Vfs& files
) {
    if (lock.id_clipped)
        return std::nullopt;
    const auto loaded = svc::input::MapStore{files}.load_joy_words(core, lock.identity(), lock.mod);
    if (!loaded)
        return std::nullopt;
    static_assert(svc::kJoyWords == JoyMapBlob::kWords, "a map file is one blob");
    std::array<std::uint32_t, JoyMapBlob::kWords> words{};
    std::ranges::transform(*loaded, words.begin(), [](svc::input::PackedKeys k) {
        return svc::input::packed_word(k);
    });
    return JoyMapBlob::of(words);
}

}
