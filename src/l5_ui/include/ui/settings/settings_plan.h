// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "app/services_view.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "svc/config/ini_scope.h"
#include "svc/config/setting_id.h"
#include "ui/ask_id.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_row_list.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/page_arg.h"
#include "ui/scripts_entry.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/find_entry.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_group_row.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/setting_jump_row.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/setting_query.h"

namespace mister::ui {

class NowPlaying;
struct HdPlanInputs;
struct PageContext;

[[nodiscard]] SettingQuery settings_query_of(SettingGroup group, SettingTier tier) noexcept;

[[nodiscard]] std::vector<svc::SettingId> settings_differing(
    const SettingAccess& access,
    const PageView& at
);

[[nodiscard]] std::unique_ptr<IRow> settings_row_for(const SettingLayoutRow& row);

[[nodiscard]] std::optional<proto::FileSize> games_free_space(const PageContext& ctx);

struct SettingsState final : public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

    SettingsState(const HdPlanInputs& in, const SettingQuery& query);
    SettingsState(const SettingsState&) = delete;
    SettingsState& operator=(const SettingsState&) = delete;

    struct Gate {
        enum class Kind : std::uint8_t { InGame, CanReload, CoreRunning, OffersScripts, CoreSets };
        Kind kind;
        svc::SettingId id = svc::SettingId::kCount;
    };

    [[nodiscard]] bool open(Gate gate) const noexcept;

    Shown shown(svc::SettingId id, const PageView& at) const override;
    void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
    Transition open(svc::SettingId id, PageCall& at) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;
    using ViewValue = decltype(app::hd::PageDescription::Row::value);

    class ScriptsVerbRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ScriptsVerbRow(std::string_view label) noexcept : label_(label) {}

        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        std::string_view label_;
    };

    class RebootAction final : public IHdActionOf<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(SettingsState& s, PageCall& at) override;
    };

    class LoadAction final : public IHdActionOf<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        enum class Which : std::uint8_t { ReloadCore, MainMenu };

        explicit LoadAction(Which which) noexcept : which_(which) {}

        Transition on_yes(SettingsState& s, PageCall& at) override;

    private:
        Which which_;
    };

    class ViewRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ViewRow(const SettingLayoutRow& row) noexcept
            : pane_(row.pane),
              label_(row.label) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        StatusPane pane_;
        std::string_view label_;
    };

    class NoteRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit NoteRow(const SettingLayoutRow& row) noexcept
            : verb_(row.verb),
              label_(row.label) {}

        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        SettingVerb verb_;
        std::string_view label_;
    };

    class StorageDeviceRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit StorageDeviceRow(std::string_view label) noexcept : label_(label) {}

        bool shown(const SettingsState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        std::string_view label_;
    };

    class StorageCheckRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit StorageCheckRow(std::string_view label) noexcept : label_(label) {}

        bool shown(const SettingsState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        std::string_view label_;
    };

    class OverrideRemoveRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit OverrideRemoveRow(svc::SettingId id) noexcept : id_(id) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        svc::SettingId id_;
    };

    class OverridePickRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit OverridePickRow(svc::SettingId id) noexcept : id_(id) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        svc::SettingId id_;
    };

    [[nodiscard]] Transition ask_scope_(svc::SettingId id, PageCall& at);

    [[nodiscard]] std::optional<Transition> scope_answer_(const PopupAnswer& answer, PageCall& at);
    [[nodiscard]] Transition scope_confirmed_(RowIndex choice, PageCall& at);
    svc::SettingId scope_asked_ = svc::SettingId::kCount;
    AskId scope_ticket_{};

    struct ChangedEntry {
        enum class Kind : std::uint8_t { Header, Recent, Differs, Unsaved };
        Kind kind = Kind::Header;
        svc::SettingId id = svc::SettingId::kCount;
        RowIndex at{};
        std::string_view text{};
        friend bool operator==(const ChangedEntry&, const ChangedEntry&) = default;
    };

    class SearchRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit SearchRow(const FindEntry::Text& text) noexcept : text_(text) {}

        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        FindEntry::Text text_;
    };

    class RecentRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit RecentRow(RowIndex at) noexcept : at_(at) {}

        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        RowIndex at_;
    };

    class ChangedRow final : public IStateRow<SettingsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ChangedRow(svc::SettingId id) : id_(id), jump_(id) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const SettingsState&,
            const RowView& cx
        ) const override;
        Transition select(SettingsState&, const RowCx& cx) override;

    private:
        svc::SettingId id_;
        SettingJumpRow jump_;
    };

    struct ChangedAsk {
        AskId ticket{};
        svc::SettingId id = svc::SettingId::kCount;
    };

    [[nodiscard]] Transition changed_confirmed_(RowIndex choice, PageCall& at);

    [[nodiscard]] Transition storage_confirmed_(RowIndex choice, PageCall& at);

    [[nodiscard]] std::optional<app::StorageDevice> storage_next_(const PageView& at) const;
    [[nodiscard]] std::optional<app::StorageDevice> storage_other_(const PageView& at) const;

    void resolve_core_(PageCall& at);

    void read_overrides_(PageCall& at);
    [[nodiscard]] bool core_scope_() const noexcept;

    [[nodiscard]] bool asks_scope_(svc::SettingId id, const PageView& at) const;
    [[nodiscard]] std::optional<svc::IniCoreName> scope_name_(
        svc::SettingId id,
        const PageView& at
    ) const;

    bool write_core_(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at);

    bool step_core_(svc::SettingId id, CycleDir dir, PageCall& at);

    Transition try_core_(svc::SettingId id, PageCall& at);
    [[nodiscard]] bool reload_known_(const PageView& at) const noexcept;

    [[nodiscard]] ViewValue headline_(StatusPane pane, const PageView& at) const;
    [[nodiscard]] ViewValue boot_switches_(const PageView& at) const;

    [[nodiscard]] bool can_lock_now_(const PageView& at) const noexcept;

    [[nodiscard]] bool can_open_console_(const PageView& at) const noexcept;
    SettingQuery query_;
    SettingAccess access_;
    infra::Tally refusals_{};
    ScriptsEntry scripts_entry_;

    bool core_running_ = false;
    bool offers_scripts_ = false;
    bool can_reload_ = false;

    bool in_game_ = false;

    bool asks_ = false;
    bool shows_drives_ = false;

    std::optional<svc::IniCoreName> core_{};

    std::array<bool, svc::kSettingCount> core_sets_{};
    std::vector<svc::SettingId> listed_{};

    std::vector<ChangedEntry> changed_seen_{};

    std::optional<RowKey> first_hit_{};
    ChangedAsk changed_{};
    AskId storage_ticket_{};
};

class SettingsPlan final : public HdRowPlan<SettingsState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    SettingsPlan(const HdPlanInputs& in, const SettingQuery& query);
    SettingsPlan(const SettingsPlan&) = delete;
    SettingsPlan& operator=(const SettingsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    void refresh(PageCall& at) override;

    Transition on_tick(PageCall& at) override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
    std::optional<RowKey> preferred_focus(const PageView& at) const noexcept override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] app::StatusDemand status_demand() const override;
    Footnote row_footnote(RowIndex i, const PageView& at) const override;

private:
    using State = SettingsState;
    using ChangedEntry = State::ChangedEntry;
    using Entry = HdRowList<State>::Entry;
    void build_group_(const SettingQuery::ByGroup& q, PageCall& at);
    void build_matching_(const SettingQuery::Matching& q);
    void build_changed_(SettingQuery::ListPage page);

    [[nodiscard]] std::vector<ChangedEntry> changed_entries_(const PageView& at) const;
    void build_jumps_(bool unwired_only, SettingQuery::ListPage page, PageCall& at);
    void build_overrides_(PageCall& at);
    void build_pick_(SettingQuery::ListPage page);

    void add_override_(svc::SettingId id, bool always_shown);

    Entry& add_laid_(const SettingLayoutRow& laid, std::unique_ptr<IRow> row);
    void add_verb_(const SettingLayoutRow& row, PageCall& at);

    template <class R>
    Entry& add_gated_(std::unique_ptr<R> row, SettingsState::Gate gate);
};

}
