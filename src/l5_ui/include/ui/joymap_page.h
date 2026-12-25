// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/input/joymap_ends.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "svc/input/input_service.h"
#include "svc/input/mapping_wizard.h"
#include "ui/page.h"
#include "ui/joymap_blob.h"
#include "ui/joymap_prompt.h"
#include "svc/types.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

[[nodiscard]] bool persist_joymap(
    const app::input::CaptureHit& lock,
    std::string_view core,
    std::span<const std::uint32_t> words,
    app::recents::UiWriteLane& writes
);

[[nodiscard]] std::optional<JoyMapBlob> load_joymap(
    const app::input::CaptureHit& lock,
    std::string_view core,
    const svc::Vfs& files
);

class JoyMapPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {

        infra::OptRef<const app::input::JoyMapEnds> ends{};
        infra::OptRef<app::recents::UiWriteLane> writes{};
        bool front_end = false;
        std::string core;
        std::string j_names;
    };

    explicit JoyMapPage(Spec spec);

    ~JoyMapPage() override;
    JoyMapPage(const JoyMapPage&) = delete;
    JoyMapPage& operator=(const JoyMapPage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(JoyMapPage);
        return PageId::JoyMap;
    }

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;

    MenuMask mask() const override;

    void set_selection(RowIndex i) override {
        TASTY_SEAT_BODY(JoyMapPage);
        if (alt_answer_)
            alt_answer_ = i;
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(JoyMapPage);
        return alt_answer_.value_or(RowIndex{});
    }

    bool take_user_hold(UserHold hold) override;

    PageFacts facts() const override {
        TASTY_SEAT_BODY(JoyMapPage);
        PageFacts f{};
        f.wake_every_round = !done_;
        f.allows_global_hotkeys = false;
        f.takes_presses = !done_ && !alt_answer_;
        return f;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(JoyMapPage);
        return refusals_;
    }

    const std::vector<JoyMapPrompt>& prompts() const noexcept { return prompts_; }

    std::size_t current() const noexcept { return cur_; }

    bool locked() const noexcept { return lock_.has_value(); }

    bool done() const noexcept { return done_; }

    bool saved() const noexcept { return saved_; }

    app::CaptureToken arm_token() const noexcept { return token_; }

    svc::input::MappingWizard wizard() const noexcept { return wizard_; }

private:
    enum class RowRole : std::uint8_t { Line, Legend, Choice };

    template <class Visit>
    void for_each_row(Visit&& visit) const;

    std::optional<svc::EvdevCode> captured_code(std::size_t i) const noexcept;

    [[nodiscard]] app::input::CaptureMode arm_mode_() const noexcept;

    [[nodiscard]] bool mapping_core_pad_() const noexcept;

    [[nodiscard]] bool testing_() const noexcept;

    [[nodiscard]] bool lock_to_(const app::input::CaptureHit& hit, const PageContext& ctx);
    Transition go_to_(std::size_t next);
    Transition skip_();

    Transition end_pass_();
    Transition answer_alt_(const UiEvent& ev);
    void clear_all_();
    Transition test_(const app::input::CaptureHit& hit, const PageContext& ctx);
    Transition axis_(const app::input::CaptureHit& hit, const PageContext& ctx);
    Transition on_menu_(const app::input::CaptureHit& hit, const PageContext& ctx);
    [[nodiscard]] bool test_axis_found_(svc::EvdevCode axis) const noexcept;

    void arm_next();
    void rebegin();
    void disarm();

    bool wizard_advance_into(svc::input::MappingWizard::Step want);
    void record(const JoyMapPrompt& p, const app::input::CaptureHit& hit);

    [[nodiscard]] bool taken_(const JoyMapPrompt& p, svc::EvdevCode code) const;
    void store_();
    Transition finish(bool save);

    Spec spec_;
    MapScope scope_ = MapScope::Core;
    std::vector<JoyMapPrompt> prompts_;
    JoyMapBlob blob_{};
    std::size_t cur_ = 0;
    app::CaptureToken token_{};
    bool armed_ = false;
    bool done_ = false;
    bool saved_ = false;
    BlobWord next_test_axis_ = JoyMapBlob::kTestAxes;

    std::optional<os::RawMonotonicClock::time_point> menu_down_{};
    bool canceling_ = false;
    bool clear_key_down_ = false;
    bool clearing_ = false;
    WordHalf half_ = WordHalf::Primary;
    bool offers_alt_ = false;
    std::optional<RowIndex> alt_answer_{};

    enum class Reset : std::uint8_t { None, Held, Done };
    Reset reset_ = Reset::None;

    std::optional<app::input::CaptureHit> lock_;

    svc::input::MappingWizard wizard_{};
    app::input::CaptureHitCell::Reader hit_reader_{};
    infra::Tally refusals_{};
};

}
