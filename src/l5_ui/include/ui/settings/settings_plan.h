// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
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
#include "ui/confirm_host.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_gated_row.h"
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

[[nodiscard]] std::vector<svc::SettingId> settings_differing(const SettingAccess& access);

[[nodiscard]] std::unique_ptr<IRow> settings_row_for(const SettingLayoutRow& row);

[[nodiscard]] std::optional<proto::FileSize> games_free_space(const PageContext& ctx);

class SettingsPlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    SettingsPlan(const HdPlanInputs& in, const SettingQuery& query);
    SettingsPlan(const SettingsPlan&) = delete;
    SettingsPlan& operator=(const SettingsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;

    Transition on_tick() override;
    Footnote footnote(const IRow& focused) const override;
    std::optional<RowKey> preferred_focus() const noexcept override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] app::StatusDemand status_demand() const override;

    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    using ViewValue = decltype(app::hd::PageDescription::Row::value);

    class ScriptsVerbRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ScriptsVerbRow(SettingsPlan& plan, std::string_view label) noexcept
            : plan_(plan),
              label_(label) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        std::string_view label_;
    };

    class RebootAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit RebootAction(SettingsPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        SettingsPlan& plan_;
    };

    class LoadAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        enum class Which : std::uint8_t { ReloadCore, MainMenu };

        LoadAction(SettingsPlan& plan, Which which) noexcept : plan_(plan), which_(which) {}

        Transition on_yes() override;

    private:
        SettingsPlan& plan_;
        Which which_;
    };

    class ViewRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ViewRow(SettingsPlan& plan, const SettingLayoutRow& row) noexcept
            : plan_(plan),
              pane_(row.pane),
              label_(row.label) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        StatusPane pane_;
        std::string_view label_;
    };

    class NoteRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        NoteRow(SettingsPlan& plan, const SettingLayoutRow& row) noexcept
            : plan_(plan),
              verb_(row.verb),
              label_(row.label) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        SettingVerb verb_;
        std::string_view label_;
    };

    class StorageDeviceRow final : public IRow, private IConfirmHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        StorageDeviceRow(SettingsPlan& plan, std::string_view label) noexcept
            : plan_(plan),
              label_(label) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        Transition on_confirm(RowIndex choice) override;

        [[nodiscard]] std::optional<app::StorageDevice> next_() const;

        [[nodiscard]] std::optional<app::StorageDevice> other_() const;

        SettingsPlan& plan_;
        std::string_view label_;
    };

    class OverrideRemoveRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        OverrideRemoveRow(SettingsPlan& plan, svc::SettingId id) noexcept : plan_(plan), id_(id) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        svc::SettingId id_;
    };

    class OverridePickRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        OverridePickRow(SettingsPlan& plan, svc::SettingId id) noexcept : plan_(plan), id_(id) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        svc::SettingId id_;
    };

    class ScopeAsk final : private IConfirmHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ScopeAsk(SettingsPlan& plan) noexcept : plan_(plan) {}

        Transition open(svc::SettingId id);

    private:
        Transition on_confirm(RowIndex choice) override;

        SettingsPlan& plan_;
        svc::SettingId asked_ = svc::SettingId::kCount;
    };

    struct ChangedEntry {
        enum class Kind : std::uint8_t { Header, Recent, Differs, Unsaved };
        Kind kind = Kind::Header;
        svc::SettingId id = svc::SettingId::kCount;
        RowIndex at{};
        std::string_view text{};
        friend bool operator==(const ChangedEntry&, const ChangedEntry&) = default;
    };

    class SearchRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SearchRow(SettingsPlan& plan, const FindEntry::Text& text) noexcept
            : plan_(plan),
              text_(text) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        FindEntry::Text text_;
    };

    class RecentRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        RecentRow(SettingsPlan& plan, RowIndex at) noexcept : plan_(plan), at_(at) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        RowIndex at_;
    };

    class ChangedRow final : public IRow, private IConfirmHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ChangedRow(SettingsPlan& plan, svc::SettingId id) : plan_(plan), id_(id), jump_(id) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx& cx) const override;
        Transition select(const RowCx&) override;

    private:
        Transition on_confirm(RowIndex choice) override;

        SettingsPlan& plan_;
        svc::SettingId id_;
        SettingJumpRow jump_;
    };

    void build_group_(const SettingQuery::ByGroup& q);
    void build_matching_(const SettingQuery::Matching& q);
    void build_changed_(SettingQuery::ListPage page);

    [[nodiscard]] std::vector<ChangedEntry> changed_entries_() const;
    void build_jumps_(bool unwired_only, SettingQuery::ListPage page);
    void build_overrides_();
    void build_pick_(SettingQuery::ListPage page);

    void add_override_(svc::SettingId id, bool always_shown);

    void resolve_core_();

    void read_overrides_();
    [[nodiscard]] bool core_scope_() const noexcept;

    [[nodiscard]] bool asks_scope_(svc::SettingId id) const;
    [[nodiscard]] std::optional<svc::IniCoreName> scope_name_(svc::SettingId id) const;

    bool write_core_(svc::SettingId id, const svc::SettingEdit& edit);

    bool step_core_(svc::SettingId id, CycleDir dir);

    Transition try_core_(svc::SettingId id);
    IRow& add_(std::unique_ptr<IRow> row);

    IRow& add_laid_(const SettingLayoutRow& laid, std::unique_ptr<IRow> row);
    void add_verb_(const SettingLayoutRow& row);

    IRow& add_gated_(std::unique_ptr<IRow> row, const bool& when);
    void add_help_(const IRow& row, std::string_view help);
    [[nodiscard]] bool reload_known_() const noexcept;

    [[nodiscard]] ViewValue headline_(StatusPane pane) const;
    [[nodiscard]] ViewValue boot_switches_() const;

    [[nodiscard]] bool can_lock_now_() const noexcept;

    [[nodiscard]] bool can_open_console_() const noexcept;

    SettingQuery query_;
    PageContext& ctx_;
    const NowPlaying& now_playing_;
    SettingAccess access_;
    infra::Tally refusals_{};
    ScriptsEntry scripts_entry_;
    RebootAction reboot_action_{*this};
    LoadAction reload_action_{*this, LoadAction::Which::ReloadCore};
    LoadAction main_menu_action_{*this, LoadAction::Which::MainMenu};

    bool core_running_ = false;
    bool can_reload_ = false;

    bool in_game_ = false;

    bool asks_ = false;
    bool shows_drives_ = false;

    std::optional<svc::IniCoreName> core_{};

    std::array<bool, svc::kSettingCount> core_sets_{};
    std::vector<svc::SettingId> listed_{};

    std::vector<ChangedEntry> changed_seen_{};

    std::optional<RowKey> first_hit_{};
    ScopeAsk scope_ask_{*this};

    struct Help {
        std::reference_wrapper<const IRow> row;
        std::string_view text;
    };

    std::vector<Help> helps_;

    ISettingHost& host_{*this};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
