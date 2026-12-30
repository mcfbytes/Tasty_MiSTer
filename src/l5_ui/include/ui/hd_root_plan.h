// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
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
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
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

struct HdRootState final {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdRootState(const HdPlanInputs& in);
    HdRootState(const HdRootState&) = delete;
    HdRootState& operator=(const HdRootState&) = delete;

    enum class RootRow : std::uint8_t {
        Resume,
        SaveState,
        LoadState,
        GameFile,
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
        {RootRow::GameFile, false, false, app::hd::IconId::Folder},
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
    static_assert(kRows <= app::hd::PageDescription::kMaxRows);

    static_assert(kRows - 1 + kReserved <= app::hd::PageDescription::kMaxRows);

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

    struct Pick {
        infra::OptRef<const OptionItem> item{};
        std::string label;
    };
    enum class PickSlot : std::uint8_t { Primary, GameFile };

    [[nodiscard]] const Pick& pick_of_(PickSlot slot) const noexcept {
        return slot == PickSlot::Primary ? primary_ : game_file_;
    }

    class LoadRow final : public IStateRow<HdRootState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        LoadRow(PickSlot slot, app::hd::IconId file_icon) noexcept
            : slot_(slot),
              file_icon_(file_icon) {}

        bool shown(const HdRootState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdRootState&,
            const RowView& cx
        ) const override;
        Transition select(HdRootState&, const RowCx& cx) override;

    private:
        PickSlot slot_;
        app::hd::IconId file_icon_;
    };

    class StateRow final : public IStateRow<HdRootState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit StateRow(ConfigSlotsMode mode) noexcept : mode_(mode) {}

        bool shown(const HdRootState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdRootState&,
            const RowView& cx
        ) const override;
        Transition select(HdRootState&, const RowCx& cx) override;

    private:
        ConfigSlotsMode mode_;
    };

    class ResetAction final : public IHdActionOf<HdRootState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(HdRootState& s, PageCall& at) override;
    };

    class MainMenuAction final : public IHdActionOf<HdRootState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(HdRootState& s, PageCall& at) override;
    };

    void walk_(const proto::ItemTable& table, const BuildEnv& env, PageCall& at);

    [[nodiscard]] bool fits_game_row_(const PageView& at) const noexcept;

    void gate_(PageCall& at) noexcept;

    [[nodiscard]] const std::optional<proto::BitField>& trigger_(
        ConfigSlotsMode mode,
        const PageView& at
    ) const noexcept;
    [[nodiscard]] bool state_shown_(ConfigSlotsMode mode, const PageView& at) const noexcept;
    Transition state_select_(ConfigSlotsMode mode, PageCall& at);
    Transition reset_yes_(PageCall& at);
    Transition main_menu_yes_(PageCall& at);
    const bool table_settings_;
    PlaceFacts facts_;
    SlotPickHost::Env env_;
    HdPage0Walk page0_;
    std::optional<SlotPickHost> picks_;
    Pick primary_{};
    Pick game_file_{};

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
    infra::Tally refusals_{};
    enum class Gate : std::uint8_t {
        Resume,
        Media,
        Recent,
        Cheats,
        Reset,
        MainMenu,
        CoreSettings,
        Volume,
    };
    [[nodiscard]] bool open(Gate gate) const noexcept;

    bool has_volume_ = false;
};

class HdRootPlan final : public HdRowPlan<HdRootState>, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdRootPlan(const HdPlanInputs& in);
    HdRootPlan(const HdRootPlan&) = delete;
    HdRootPlan& operator=(const HdRootPlan&) = delete;
    PageId id() const override;

    PageFacts facts() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    bool remembers_focus() const noexcept override;
    bool hub() const noexcept override;
    void refresh(PageCall& at) override;
    infra::OptRef<IHdRewalk> rewalker() override;
    void rewalk(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
    using RootRow = HdRootState::RootRow;
    static constexpr app::hd::RowTier kTier = HdRootState::kTier;

private:
    void add_root_row_(RootRow row, const HdPlanInputs& in, std::unique_ptr<IRow>& volume);
};

}
