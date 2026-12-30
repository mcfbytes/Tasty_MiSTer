// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/item_table.h"
#include "ui/build_env.h"
#include "ui/classic_options_view.h"
#include "ui/hd_options_spec.h"
#include "ui/hd_options_view.h"
#include "ui/options_view.h"
#include "ui/options_desk.h"
#include "ui/options_model.h"
#include "ui/option_item.h"
#include "ui/page.h"
#include "ui/types.h"
#include "svc/types.h"
#include "ui/core_place.h"

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

class CoreOptionsPage final : public Page, public IMaskRebuild, public ICorePage {
    TASTY_SEAT_RESIDENT(Ui);

public:
    CoreOptionsPage(
        const proto::ItemTable& table,
        const BuildEnv& env,
        std::string_view title,
        PageCall& at
    );

    CoreOptionsPage(
        const proto::ItemTable& table,
        const BuildEnv& env,
        std::string_view title,
        const HdOptionsSpec& hd,
        PageCall& at
    );
    ~CoreOptionsPage() override;

    PageId id() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->id();
    }

    void on_enter(PageCall& at) override;

    bool walk(PageWalk& out, const PageView& at) const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->walk(out, desk_, at);
    }

    Transition handle(const UiEvent& ev, PageCall& at) override;
    std::optional<Transition> on_answer(const PopupAnswer& answer, PageCall& at) override;

    MenuMask mask(const PageView& at) const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->mask(desk_, at);
    }

    void set_selection(RowIndex i, PageCall& at) override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        view_->set_selection(i, desk_, at);
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->selection();
    }

    infra::OptRef<IMaskRebuild> mask_rebuild() override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return infra::OptRef<IMaskRebuild>{*this};
    }

    proto::SubmenuNo page() const noexcept override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return desk_.model().page();
    }

    infra::OptRef<ICorePage> core_page() override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return infra::OptRef<ICorePage>{*this};
    }

    CorePlace place() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return CorePlace{.page = id(), .submenu = desk_.model().page(), .row = view_->selection()};
    }

    void take_up(const CorePlace& p, PageCall& at) override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        view_->set_selection(p.row, desk_, at);
    }

    PageFacts facts() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        PageFacts f{};
        f.allows_cfg_switch = desk_.model().page() == proto::kRootSubmenu;
        return f;
    }

    const OptionsModel& model() const noexcept {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return desk_.model();
    }

    void rebuild(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) override;

    void offer_manual(std::string rel) noexcept {
        TASTY_SEAT_BODY(CoreOptionsPage);
        desk_.offer_manual(std::move(rel));
    }

    [[nodiscard]] bool empty(const PageView& at) const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->empty(desk_, at);
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return desk_.refusals().sum(view_->refusals());
    }

private:
    friend struct CoreOptionsPageTestAccess;

    void first_walk_(const proto::ItemTable& table, const BuildEnv& env, PageCall& at);

    OptionsDesk desk_;
    std::unique_ptr<IOptionsView> view_;
};

}
