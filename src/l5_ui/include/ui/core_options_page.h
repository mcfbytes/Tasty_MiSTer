// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/link_tx_channel.h"
#include "app/ui_request_ring.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/conf_str.h"
#include "ui/build_env.h"
#include "ui/classic_options_view.h"
#include "ui/hd_options_view.h"
#include "ui/options_surface.h"
#include "ui/options_view.h"
#include "ui/options_model.h"
#include "ui/option_item.h"
#include "ui/page.h"
#include "ui/slot_pick_host.h"
#include "ui/status_view.h"
#include "ui/types.h"
#include "svc/types.h"

namespace mister::ui {

class CoreOptionsPage final : public Page, public IMaskRebuild, private IOptionsSurface {
    TASTY_SEAT_RESIDENT(Ui);

public:
    CoreOptionsPage(
        const proto::ItemTable& table,
        const BuildEnv& env,
        std::string_view title,
        infra::OptRef<const StatusView> status = {}
    );

    CoreOptionsPage(
        const proto::ItemTable& table,
        const BuildEnv& env,
        std::string_view title,
        infra::OptRef<const StatusView> status,
        const HdOptionsView::Spec& hd
    );
    ~CoreOptionsPage() override;

    PageId id() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->id();
    }

    void on_enter(PageContext& ctx) override;

    bool walk(PageWalk& out) const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->walk(out);
    }

    Transition handle(const UiEvent& ev) override;

    MenuMask mask() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->mask();
    }

    void set_selection(RowIndex i) override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        view_->set_selection(i);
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
        return model_.page();
    }

    PageFacts facts() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        PageFacts f{};
        f.allows_cfg_switch = model_.page() == proto::kRootSubmenu;
        return f;
    }

    proto::FieldValue status_field(BitField b) const noexcept {
        return status_ ? status_->field(b) : proto::FieldValue{};
    }

    const OptionsModel& model() const noexcept override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return model_;
    }

    void rebuild(const proto::ItemTable& table, const BuildEnv& env) override;

    std::string compose(const OptionItem& it) const;

    [[nodiscard]] bool empty() const {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->empty();
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return refusals_.sum(view_->refusals()).sum(picks_ ? picks_->refusals() : infra::Tally{});
    }

    infra::Tally commands_published() const noexcept {
        return published_.sum(picks_ ? picks_->commands_published() : infra::Tally{});
    }

    RowIndex first_row() const noexcept {
        if (classic_)
            return classic_->first_row();
        return RowIndex{};
    }

private:
    void first_walk_(const proto::ItemTable& table, const BuildEnv& env);

    void refuse() override;
    void write_status(BitField bits, proto::FieldValue value) override;
    void toggle(BitField bits, bool ex) override;

    Transition open_browser(const OptionItem& it) override;

    PageId core_page(CorePage which) const override;

    std::string_view heading() const override;
    proto::FieldValue field(BitField bits) const override;
    StatusView live_words() const override;
    Transition open_recents(const OptionItem& it) override;
    void save_config() override;

    template <class A>
    void push_op(const A& op);

    OptionsModel model_;

    std::string title_;

    SlotPickHost::Env env_;
    infra::OptRef<const StatusView> status_;
    infra::OptRef<app::UiRequestRing> asks_{};
    infra::OptRef<app::LinkTxChannel<SeatTag::Ui>> link_tx_{};

    std::optional<SlotPickHost> picks_;
    infra::Tally refusals_{};
    infra::Tally published_{};

    std::unique_ptr<IOptionsView> view_;

    infra::OptRef<ClassicOptionsView> classic_;

    infra::OptRef<HdOptionsView> hd_;
};

}
