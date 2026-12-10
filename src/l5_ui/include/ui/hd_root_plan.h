// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rewalk.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_close_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/config_slots_mode.h"
#include "ui/hd_page0_walk.h"
#include "ui/options_model.h"
#include "ui/place_facts.h"
#include "ui/placer.h"
#include "ui/slot_pick_host.h"
#include "proto/bit_field.h"
#include "svc/types.h"

namespace mister::app::recents {
class RecentGames;
}

namespace mister::ui {

class NowPlaying;
class OptionItem;
struct CoreVerbs;
struct HdPlanInputs;
struct PageContext;

class HdRootPlan final : public IHdPlan, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdRootPlan(const HdPlanInputs& in);
    HdRootPlan(const HdRootPlan&) = delete;
    HdRootPlan& operator=(const HdRootPlan&) = delete;

    PageId id() const override;

    PageFacts facts() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    bool remembers_focus() const noexcept override;
    bool hub() const noexcept override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    infra::OptRef<IHdRewalk> rewalker() override;
    void rewalk(const proto::ItemTable& table, const BuildEnv& env) override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] std::uint32_t commands_published() const noexcept;

    enum class RootRow : std::uint8_t {
        Resume,
        SaveState,
        LoadState,
        Load,
        Media,
        Recent,
        Cheats,
        Reset,
        MainMenu,
        Settings,
        CoreSettings,
        Volume
    };

    struct RootRowSpec {
        RootRow row;
        bool pinned;
        bool reserved;
        app::hd::IconId icon;
    };

    static constexpr RootRowSpec kRootRows[] = {
        {RootRow::Resume, false, false, app::hd::IconId::Play},
        {RootRow::SaveState, false, true, app::hd::IconId::SaveState},
        {RootRow::LoadState, false, true, app::hd::IconId::LoadState},
        {RootRow::Load, false, false, app::hd::IconId::Folder},
        {RootRow::Media, false, false, app::hd::IconId::Media},
        {RootRow::Recent, false, false, app::hd::IconId::Recent},
        {RootRow::Cheats, false, false, app::hd::IconId::Cheat},
        {RootRow::Reset, false, false, app::hd::IconId::Reset},
        {RootRow::MainMenu, false, false, app::hd::IconId::Home},
        {RootRow::Settings, true, false, app::hd::IconId::Settings},
        {RootRow::CoreSettings, true, false, app::hd::IconId::CoreOptions},
        {RootRow::Volume, true, false, app::hd::IconId::Sound}
    };

    static constexpr std::size_t kReserved = [] consteval {
        std::size_t n = 0;
        for (const RootRowSpec& r : kRootRows) {
            if (r.reserved)
                ++n;
        }
        return n;
    }();
    static constexpr std::size_t kRows = std::size(kRootRows) - kReserved;
    static_assert(kRows + kReserved <= app::hd::PageDescription::kMaxRows);

    static constexpr std::uint8_t kPinned = [] consteval {
        std::uint8_t pinned = 0;
        for (const RootRowSpec& r : kRootRows) {
            if (r.pinned)
                ++pinned;
        }
        return pinned;
    }();
    static_assert(kPinned <= kRows);

    [[nodiscard]] static constexpr app::hd::IconId icon_of(RootRow row) noexcept {
        for (const RootRowSpec& r : kRootRows) {
            if (r.row == row)
                return r.icon;
        }
        return app::hd::IconId::None;
    }

    static_assert(
        [] consteval {
            bool pinned_seen = false;
            for (const RootRowSpec& r : kRootRows) {
                if (!r.pinned && pinned_seen)
                    return false;
                pinned_seen = pinned_seen || r.pinned;
            }
            return true;
        }(),
        "the pinned rows must be the tail of kRootRows"
    );

    static_assert(
        [] consteval {
            for (const RootRowSpec& r : kRootRows) {
                if (r.icon == app::hd::IconId::None)
                    return false;
            }
            return true;
        }(),
        "every root row names its icon"
    );

    static constexpr app::hd::RowTier kTier = app::hd::RowTier::Verb;

private:
    class Iconed final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Iconed(IRow& row, const bool& when, app::hd::IconId icon) noexcept
            : row_(row),
              when_(when),
              icon_(icon) {}

        bool shown() const override;
        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx& cx) const override;
        Transition select(const RowCx& cx) override;
        Transition step(CycleDir dir, const RowCx& cx) override;

    private:
        IRow& row_;
        const bool& when_;
        app::hd::IconId icon_;
    };

    class LoadRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit LoadRow(HdRootPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdRootPlan& plan_;
    };

    class StateRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        StateRow(HdRootPlan& plan, ConfigSlotsMode mode) noexcept : plan_(plan), mode_(mode) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdRootPlan& plan_;
        ConfigSlotsMode mode_;
    };

    class ResetAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ResetAction(HdRootPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdRootPlan& plan_;
    };

    class MainMenuAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit MainMenuAction(HdRootPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdRootPlan& plan_;
    };

    void walk_(const proto::ItemTable& table, const BuildEnv& env);

    [[nodiscard]] IRow& row_for_(RootRow row) noexcept;

    void gate_() noexcept;

    [[nodiscard]] const std::optional<proto::BitField>& trigger_(
        ConfigSlotsMode mode
    ) const noexcept;
    [[nodiscard]] bool state_shown_(ConfigSlotsMode mode) const noexcept;
    Transition state_select_(ConfigSlotsMode mode);
    Transition reset_yes_();
    Transition main_menu_yes_();

    PageContext& ctx_;
    const NowPlaying& now_playing_;
    const app::recents::RecentGames& recent_games_;
    const CoreVerbs& verbs_;
    const bool table_settings_;
    PlaceFacts facts_;
    SlotPickHost::Env env_;
    HdPage0Walk page0_;
    std::optional<SlotPickHost> picks_;
    infra::OptRef<const OptionItem> primary_{};
    std::string load_label_;

    bool has_reset_ = false;
    bool has_cheats_ = false;
    bool has_settings_ = false;

    bool has_media_ = false;

    bool has_recent_ = false;

    bool state_slot_pick_ = false;
    bool resume_ = false;
    bool cheats_ = false;
    bool reset_ = false;
    bool core_settings_ = false;
    bool main_menu_ = false;
    const bool always_ = true;
    infra::Tally refusals_{};
    std::uint32_t published_ = 0;

    ResetAction reset_action_{*this};
    MainMenuAction main_menu_action_{*this};
    HdCloseRow resume_inner_;
    Iconed resume_row_{resume_inner_, resume_, icon_of(RootRow::Resume)};
    StateRow save_state_{*this, ConfigSlotsMode::Save};
    StateRow load_state_{*this, ConfigSlotsMode::Load};
    LoadRow load_row_{*this};
    HdPushRow media_inner_;
    HdPushRow recent_inner_;
    HdPushRow cheats_inner_;
    HdAskRow reset_inner_;
    HdAskRow main_menu_inner_;
    HdPushRow settings_inner_;
    HdPushRow core_settings_inner_;
    HdSeparatorRow no_volume_;

    std::unique_ptr<IRow> volume_inner_;
    const bool has_volume_;
    Iconed media_row_;
    Iconed recent_row_;
    Iconed cheats_row_;
    Iconed reset_row_;
    Iconed main_menu_row_;
    Iconed settings_row_;
    Iconed core_settings_row_;
    Iconed volume_row_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
