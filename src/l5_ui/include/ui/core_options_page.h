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
#include "proto/bit_field.h"
#include "proto/item_table.h"
#include "ui/build_env.h"
#include "ui/classic_options_view.h"
#include "ui/docs_entry.h"
#include "ui/hd_options_spec.h"
#include "ui/hd_options_view.h"
#include "ui/options_surface.h"
#include "ui/options_view.h"
#include "ui/options_model.h"
#include "ui/option_item.h"
#include "ui/page.h"
#include "ui/held_media.h"
#include "ui/serial_desk.h"
#include "ui/slot_pick_host.h"
#include "ui/status_view.h"
#include "ui/types.h"
#include "cores/host_policy.h"
#include "svc/types.h"
#include "ui/core_place.h"

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

class CoreOptionsPage final : public Page,
                              public IMaskRebuild,
                              public ICorePage,
                              private IOptionsSurface {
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
        const HdOptionsSpec& hd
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

    infra::OptRef<ICorePage> core_page() override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return infra::OptRef<ICorePage>{*this};
    }

    CorePlace place() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return CorePlace{.page = id(), .submenu = model_.page(), .row = view_->selection()};
    }

    void take_up(const CorePlace& p) override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        view_->set_selection(p.row);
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

    void offer_manual(std::string rel) noexcept {
        TASTY_SEAT_BODY(CoreOptionsPage);
        manual_ = std::move(rel);
    }

    [[nodiscard]] bool empty() const override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return view_->empty();
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(CoreOptionsPage);
        return refusals_.sum(view_->refusals())
            .sum(picks_ ? picks_->refusals() : infra::Tally{})
            .sum(serial_.refusals())
            .sum(manual_viewer_.refusals());
    }

private:
    friend struct CoreOptionsPageTestAccess;

    void first_walk_(const proto::ItemTable& table, const BuildEnv& env);

    void refuse() override;
    void write_status(BitField bits, proto::FieldValue value) override;
    void toggle(BitField bits, bool ex) override;

    Transition open_browser(const OptionItem& it) override;

    PageId core_page(CorePage which) const override;

    Transition open_manual(std::string_view rel) override;

    std::string_view heading() const override;
    proto::FieldValue field(BitField bits) const override;
    StatusView live_words() const override;
    Transition open_recents(const OptionItem& it) override;
    void save_config() override;
    std::string held_name(const OptionItem& it) const override;

    void follow_rows_(const BuildEnv& env);

    template <class A>
    bool push_op(const A& op);

    OptionsModel model_;

    std::string title_;

    SlotPickHost::Env env_;

    infra::OptRef<const cores::HostPolicy> host_{};
    infra::OptRef<const svc::Vfs> files_{};
    HeldMedia media_{};
    infra::OptRef<const StatusView> status_;
    infra::OptRef<app::UiRequestRing> asks_{};
    infra::OptRef<app::LinkTxChannel<SeatTag::Ui>> link_tx_{};

    SerialDesk serial_{};
    std::optional<proto::StatusBit> serial_restart_option_{};

    std::string manual_{};
    DocsEntry manual_viewer_{};

    std::optional<SlotPickHost> picks_;
    infra::Tally refusals_{};

    std::unique_ptr<IOptionsView> view_;

    infra::OptRef<ClassicOptionsView> classic_;

    infra::OptRef<HdOptionsView> hd_;
};

}
