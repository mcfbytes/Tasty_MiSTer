// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "app/input/roster_entry.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/input/advanced_map.h"
#include "svc/input/device_index_maps.h"
#include "svc/types.h"
#include "ui/advanced_doc.h"
#include "ui/chord_run.h"
#include "app/map_sources.h"
#include "ui/navigator.h"
#include "ui/page.h"
#include "ui/rule_texts.h"
#include "ui/types.h"

namespace mister::svc {
class ConfigSnapshot;
}

namespace mister::ui {

class ControllerPort;

class RuleEditPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        svc::KeyHash device{};
        svc::AdvancedSlot slot{};
        std::string core;
        std::string j_names;
    };

    enum class Field : std::uint8_t { Chord, Buttons, Keys, Rate, Delete, Done, kCount };
    enum class Screen : std::uint8_t { Fields, Buttons, CaptureChord, CaptureKeys };

    RuleEditPage(Spec spec, PageCall& at);
    RuleEditPage(const RuleEditPage&) = delete;
    RuleEditPage& operator=(const RuleEditPage&) = delete;

    PageId id() const override;
    void on_exit(PageCall& at) noexcept override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    PageFacts facts() const override;

    RowIndex selection() const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] Screen screen() const noexcept { return screen_; }

    [[nodiscard]] const svc::input::AdvancedRule& rule() const noexcept { return rule_; }

private:
    struct Face;
    [[nodiscard]] Face fields_face_(const PageView& at) const;
    [[nodiscard]] Face buttons_face_() const;
    [[nodiscard]] Face capture_face_() const;

    [[nodiscard]] bool capturing_() const noexcept {
        return screen_ == Screen::CaptureChord || screen_ == Screen::CaptureKeys;
    }

    [[nodiscard]] bool keys_only_(const PageView& at) const noexcept;
    void show_(Screen screen, RowIndex cursor, PageCall& at);
    void follow_cursor_() noexcept;
    [[nodiscard]] svc::input::AdvancedCodes& side_() noexcept;
    void start_capture_(Screen screen, PageCall& at);
    void end_capture_(const svc::input::AdvancedCodes& codes, PageCall& at);
    void clear_capture_(PageCall& at);

    [[nodiscard]] Transition field_key_(const UiEvent& ev, PageCall& at);
    void button_key_(const UiEvent& ev, PageCall& at);

    [[nodiscard]] Transition keep_(const svc::input::AdvancedRule& rule, PageCall& at);

    Spec spec_;
    CoreButtonNames buttons_;
    std::optional<AdvancedDoc> doc_{};
    svc::input::DeviceIndexMaps numbering_{};
    svc::input::AdvancedRule rule_{};
    std::optional<svc::AdvancedSlot> from_{};
    Screen screen_ = Screen::Fields;
    Navigator nav_{};
    RowIndex first_line_{};
    ChordRun run_{};
    bool clearing_ = false;
    bool redraw_ = false;
    bool captured_ = false;
    infra::Tally refusals_{};
};

}
