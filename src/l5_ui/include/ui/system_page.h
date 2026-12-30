// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/audio_filter_rows.h"
#include "ui/cores_entry.h"
#include "ui/docs_entry.h"
#include "ui/page.h"
#include "ui/page_context.h"
#include "ui/reset_entry.h"
#include "ui/scripts_entry.h"
#include "ui/serial_desk.h"
#include "ui/storage_entry.h"
#include "ui/system_facts.h"
#include "app/core_name.h"
#include "app/settings_acts.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/types.h"

namespace mister::app {
class IBrowseSource;
class ICmdVerbSink;
class UiRequestRing;
class VideoFilterDesk;
}

#include "ui/reboot_hold.h"

namespace mister::ui {

using IBrowseSource = app::IBrowseSource;

class OsdStylePreference;
struct BrowserLaunch;

enum class SystemItem : std::uint8_t {
    Core = 0,
    LockOsd = 1,
    SwitchStorage = 2,
    CheckStorage = 3,
    RemapKeyboard = 4,
    DefineJoystick = 5,
    ButtonRemap = 6,
    ResetPlayers = 7,
    Uart = 8,
    VideoProc = 9,
    AudioEnable = 10,
    AudioFile = 11,
    Scripts = 12,
    Help = 13,
    About = 14,
    ResetSettings = 15,
    SaveSettings = 16,
    Reboot = 17,
    Autosave = 18,
    UseHd = 19,
    Exit = 20,

    kCount,
};

inline constexpr std::size_t kSystemItemTotal = std::to_underlying(SystemItem::kCount);
inline constexpr infra::IndexedArray<SystemItem, kSystemItemTotal, RowIndex> kSystemItems = [] {
    constexpr std::array<SystemItem, kSystemItemTotal> order{
        SystemItem::Core,          SystemItem::LockOsd,       SystemItem::SwitchStorage,
        SystemItem::CheckStorage,  SystemItem::RemapKeyboard, SystemItem::DefineJoystick,
        SystemItem::ButtonRemap,   SystemItem::ResetPlayers,  SystemItem::Uart,
        SystemItem::VideoProc,     SystemItem::AudioEnable,   SystemItem::AudioFile,
        SystemItem::Scripts,       SystemItem::Help,          SystemItem::About,
        SystemItem::ResetSettings, SystemItem::SaveSettings,  SystemItem::Reboot,
        SystemItem::Autosave,      SystemItem::UseHd,         SystemItem::Exit
    };
    infra::IndexedArray<SystemItem, kSystemItemTotal, RowIndex> t;
    for (std::size_t i = 0; i < kSystemItemTotal; ++i)
        t[RowIndex::truncating(i)] = order[i];
    return t;
}();
inline constexpr RowCount kSystemItemCount = RowCount::truncating(kSystemItemTotal);

[[nodiscard]] constexpr std::optional<SystemItem> system_item_of(RowIndex row) noexcept {
    const auto item = kSystemItems.find(row);
    if (!item)
        return std::nullopt;
    return *item;
}

[[nodiscard]] constexpr RowIndex system_row_of(SystemItem it) noexcept {
    for (std::size_t i = 0; i < kSystemItemTotal; ++i)
        if (kSystemItems[RowIndex::truncating(i)] == it)
            return RowIndex::truncating(i);
    return RowIndex::truncating(kSystemItemTotal);
}

consteval bool system_items_are_dense() {
    for (std::size_t i = 0; i < kSystemItemTotal; ++i)
        if (system_row_of(kSystemItems[RowIndex::truncating(i)]) != RowIndex::truncating(i))
            return false;
    return !system_item_of(RowIndex::truncating(kSystemItemTotal)).has_value();
}

static_assert(system_items_are_dense());

inline constexpr std::string_view kAutosaveLabel = "Auto-save to SD";
inline constexpr std::string_view kAutosaveOn = "On";
inline constexpr std::string_view kAutosaveOff = "Off";

[[nodiscard]] constexpr std::string_view autosave_word(bool on) noexcept {
    return on ? kAutosaveOn : kAutosaveOff;
}

class SystemPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    SystemPage(const SystemFacts& f, const SessionFacts& s) noexcept
        : facts_(f),
          session_(s),
          scripts_(s) {}

    PageId id() const override {
        TASTY_SEAT_BODY(SystemPage);
        return PageId::System;
    }

    MenuMask mask(const PageView& at) const override;

    void set_selection(RowIndex i, PageCall& at) override {
        TASTY_SEAT_BODY(SystemPage);
        if (!(i == sel_))
            reboot_.cancel();
        sel_ = i;
        first_line_ = viewport_(at.view());
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(SystemPage);
        return sel_;
    }

    PageFacts facts() const override {
        TASTY_SEAT_BODY(SystemPage);
        PageFacts f{};
        f.allows_cfg_switch = true;

        f.repeat_all_keys = item_selected(SystemItem::Reboot);
        return f;
    }

    void on_enter(PageCall& at) override;

    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    std::optional<Transition> on_answer(const PopupAnswer& answer, PageCall& at) override;

    Transition open_root_child(PageCall& at) override;

    void on_facts(PageCall& at) override {
        TASTY_SEAT_BODY(SystemPage);
        facts_ = at.ctx.sys;
        session_ = at.ctx.session;
        scripts_.on_facts(session_);
    }

    app::StatusDemand status_demand() const override {
        TASTY_SEAT_BODY(SystemPage);
        return app::StatusDemand::vitals();
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(SystemPage);
        return refusals_.sum(scripts_.refusals())
            .sum(cores_.refusals())
            .sum(storage_.refusals())
            .sum(docs_.refusals())
            .sum(reset_.refusals())
            .sum(audio_rows_.refusals());
    }

private:
    bool item_selected(SystemItem it) const noexcept { return sel_ == system_row_of(it); }

    [[nodiscard]] bool shown_(SystemItem it, const PageView& at) const noexcept;

    [[nodiscard]] std::string define_row_() const;

    [[nodiscard]] std::string uart_row_(const PageView& at) const;

    [[nodiscard]] RowIndex line_at_(proto::OsdRow base, const PageView& at) const noexcept;
    [[nodiscard]] RowIndex line_of_(SystemItem it, const PageView& at) const noexcept;

    [[nodiscard]] RowIndex viewport_(const PageView& at) const noexcept;

    template <class Visit>
    void for_each_row(Visit&& visit, const PageView& at) const;

    Transition open_scripts_(PageCall& at);
    Transition open_cores_(bool recents_first, PageCall& at);
    Transition reboot_release(const UiEvent& ev, PageCall& at);
    Transition use_hd_(PageCall& at);
    Transition lock_osd_(PageCall& at);

    Transition open_uart_(PageCall& at);
    Transition reset_players_(PageCall& at);
    Transition reset_settings_(PageCall& at);
    Transition select_filter_row_(SystemItem it, PageCall& at);
    Transition toggle_autosave_(PageCall& at);
    [[nodiscard]] bool write_setting_(svc::SettingId id, svc::SettingNumber value, PageCall& at);
    [[nodiscard]] bool ask_reboot_(PageCall& at);

    [[nodiscard]] bool settings_sent_(PageCall& at);

    SystemFacts facts_{};
    SessionFacts session_{};
    RowIndex sel_{};
    RowIndex first_line_{};
    infra::Tally refusals_{};
    infra::Tally published_{};

    RebootHold reboot_{};
    ScriptsEntry scripts_;
    CoresEntry cores_{};
    StorageEntry storage_{};
    DocsEntry docs_{};
    ResetEntry reset_{};

    struct CoreFacts {
        app::CoreName name{};
        app::SettingsActs acts = app::SettingsActs::SaveAndReset;
    };

    std::optional<CoreFacts> core_{};
    AudioFilterRows audio_rows_{};
    SerialDesk serial_{};
};

std::unique_ptr<SystemPage> make_system_page(const SystemFacts& facts, const SessionFacts& session);

}
