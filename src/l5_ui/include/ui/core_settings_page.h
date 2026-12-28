// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/link_tx_channel.h"
#include "app/option_cell.h"
#include "app/hd/page_description.h"
#include "app/recents/recents_store.h"
#include "app/remembered_path.h"
#include "cores/option_row.h"
#include "app/ui_request_ring.h"
#include "cores/drive_act.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "infra/prelude.h"
#include "ui/held_media.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/browser_session.h"
#include "ui/core_place.h"
#include "ui/options_keys.h"
#include "ui/page.h"
#include "svc/types.h"

namespace mister::app {
class PicturePlaceDesk;
}

namespace mister::ui {

struct BrowserLaunch;
class SlotStarts;

class CoreSettingsPage final : public Page,
                               public IBrowserHost,
                               public ICorePage,
                               public IMaskRebuild {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {

        const app::OptionTable& table;
        proto::SubmenuNo page{};
        std::string title{};

        proto::OsdMask osd_mask{};

        std::string_view custom_aspect_ratio[2]{};

        proto::BindGeneration conf_gen{};

        app::RememberedStem file_stem{};

        infra::OptRef<const cores::HostPolicy> host{};
    };

    explicit CoreSettingsPage(Spec s);

    PageId id() const override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return PageId::CoreSettings;
    }

    proto::SubmenuNo page() const noexcept override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return page_;
    }

    infra::OptRef<IMaskRebuild> mask_rebuild() override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return infra::OptRef<IMaskRebuild>{*this};
    }

    void rebuild(const proto::ItemTable& table, const BuildEnv& env) override;

    [[nodiscard]] bool empty() const override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return selectable_.empty();
    }

    PageFacts facts() const override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        PageFacts f{};
        f.allows_cfg_switch = page_ == proto::kRootSubmenu;
        return f;
    }

    infra::OptRef<ICorePage> core_page() override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return infra::OptRef<ICorePage>{*this};
    }

    CorePlace place() const override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return CorePlace{
            .page = id(),
            .submenu = page_,
            .row = sel_,
            .owes_reset = armed_,
            .resumes_from_itself = true
        };
    }

    void take_up(const CorePlace& p) override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        set_selection(p.row);
        armed_ = p.owes_reset;
    }

    void on_enter(PageContext& ctx) override;

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

    [[nodiscard]] std::string row_text(RowIndex drawn) const;

    [[nodiscard]] RowCount drawn_rows() const noexcept { return exit_drawn().before() + kOneRow; }

    [[nodiscard]] RowCount selectable_rows() const noexcept { return selectable_; }

    [[nodiscard]] RowIndex first_row() const noexcept { return first_row_; }

    MenuMask mask() const override;

    void set_selection(RowIndex i) override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        sel_ = i;
        track_viewport();
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return sel_;
    }

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;
    Transition on_eject() override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(CoreSettingsPage);
        return refusals_;
    }

    bool reset_armed() const noexcept { return armed_; }

private:
    struct Line {
        RowIndex ordinal{};
        proto::OptionRowIndex index{};
        bool selectable = false;
    };

    void walk_rows_();

    [[nodiscard]] RowIndex ordinal_from_(proto::OptionRowIndex index) const noexcept;
    void ask_mount(proto::IoIndex slot, std::string_view path);

    void ask_reset(proto::ResetEdge edge);

    void ask_relink(proto::FieldValue choice);

    template <class A>
    [[nodiscard]] bool push_op(const A& op);

    void step_file(const Line& l, const cores::OptionRow::FileArm& file, bool minus);
    void ask_drives(const Line& l, cores::DriveAct act);
    void eject_counted_drives();
    void select_next_drive();

    [[nodiscard]] bool opened_by_returning_link() const noexcept;
    void track_viewport() noexcept;

    template <class Visit>
    void for_each_row(Visit&& visit) const;

    [[nodiscard]] std::string compose(const Line& l) const;

    [[nodiscard]] bool host_on(const app::OptionTable::Row& r) const noexcept;
    Transition act_on_host(const Line& l, const OptionsKeys& keys);

    [[nodiscard]] app::hd::PageDescription::Row hd_row(
        infra::OptRef<const Line> line,
        std::string_view text,
        bool stippled
    ) const;

    [[nodiscard]] std::optional<Glyph> leftchar_of(proto::OsdRow row, bool ring) const noexcept;

    [[nodiscard]] std::string cycle_value(const app::OptionTable::Row& r) const;

    [[nodiscard]] std::string value_label(
        const cores::OptionRow::CycleArm& d,
        proto::FieldValue slot
    ) const;
    [[nodiscard]] proto::FieldValue drawn_choice(const app::OptionTable::Row& r) const;
    [[nodiscard]] infra::OptRef<const Line> line_for_ordinal(RowIndex o) const noexcept;
    [[nodiscard]] RowIndex exit_drawn() const noexcept;

    [[nodiscard]] RowIndex exit_ordinal() const noexcept { return row_after(selectable_); }

    [[nodiscard]] BrowserSession::Request browser_request(const app::OptionTable::Row& r);

    [[nodiscard]] std::string start_for_(const cores::OptionRow::FileArm& file);
    Transition open_browser(const app::OptionTable::Row& r, bool recents_first);
    Transition leave();

    const app::OptionTable& table_;
    proto::SubmenuNo page_;
    std::string title_;
    proto::OsdMask osd_mask_;
    std::string_view arc_[2]{};
    bool menu_returns_ = false;

    std::vector<Line> lines_;
    RowCount selectable_{};

    infra::OptRef<app::UiRequestRing> asks_{};
    proto::BindGeneration conf_gen_{};
    infra::OptRef<app::LinkTxChannel<SeatTag::Ui>> link_tx_{};
    infra::OptRef<BrowserLaunch> browser_{};
    infra::OptRef<app::recents::RecentsStore> recents_{};
    infra::OptRef<app::PicturePlaceDesk> picture_{};
    std::string core_dir_;
    app::RememberedStem file_stem_{};
    infra::OptRef<SlotStarts> starts_{};
    HeldMedia media_{};

    RowIndex sel_{};
    RowIndex first_row_{};
    bool armed_ = false;
    proto::IoIndex pending_slot_{};

    infra::OptRef<const cores::OptionRow::FileArm> pending_file_{};
    infra::Tally refusals_{};
};

}
