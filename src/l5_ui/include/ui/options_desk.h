// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "app/link_tx_channel.h"
#include "app/ui_request_ring.h"
#include "cores/host_policy.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/bit_field.h"
#include "proto/item_table.h"
#include "svc/types.h"
#include "ui/build_env.h"
#include "ui/docs_entry.h"
#include "ui/held_media.h"
#include "ui/option_item.h"
#include "ui/options_model.h"
#include "ui/options_surface.h"
#include "ui/serial_desk.h"
#include "ui/slot_pick_host.h"
#include "ui/status_view.h"

namespace mister::ui {

struct PopupAnswer;

class OptionsDesk final : public IOptionsSurface {
    TASTY_SEAT_RESIDENT(Ui);

public:
    OptionsDesk(std::string_view title, const BuildEnv& env, bool hd_tree);
    OptionsDesk(const OptionsDesk&) = delete;
    OptionsDesk& operator=(const OptionsDesk&) = delete;

    void follow(const BuildEnv& env);

    void refollow(const BuildEnv& env);
    void walk_table(const proto::ItemTable& table, const BuildEnv& walked);

    void enter(PageCall& at);

    [[nodiscard]] std::optional<Transition> answer_pick(const PopupAnswer& answer, PageCall& at);
    void offer_manual(std::string rel) noexcept;
    [[nodiscard]] bool has_manual() const noexcept;
    [[nodiscard]] const SlotPickHost::Env& env() const noexcept;

    [[nodiscard]] infra::Tally refusals() const noexcept;

    void refuse() override;
    void write_status(BitField bits, proto::FieldValue value, PageCall& at) override;
    void toggle(BitField bits, bool ex, PageCall& at) override;

    Transition open_browser(const OptionItem& it, PageCall& at) override;

    PageId core_page(CorePage which) const override;

    Transition open_manual(std::string_view rel, PageCall& at) override;

    const OptionsModel& model() const override;
    std::string_view heading() const override;
    proto::FieldValue field(BitField bits, const PageView& at) const override;
    bool unsaved(const PageView& at) const override;
    Transition open_recents(const OptionItem& it, PageCall& at) override;
    void save_config(PageCall& at) override;
    std::string held_name(const OptionItem& it, const PageView& at) const override;

private:
    friend struct OptionsDeskTestAccess;

    [[nodiscard]] infra::OptRef<const HeldMedia> held_start_() const noexcept;

    template <class A>
    bool push_op(const A& op, PageCall& at);

    OptionsModel model_;

    std::string title_;

    SlotPickHost::Env env_;

    infra::OptRef<const cores::HostPolicy> host_{};
    HeldMedia media_{};

    SerialDesk serial_{};
    std::optional<proto::StatusBit> serial_restart_option_{};

    std::string manual_{};
    DocsEntry manual_viewer_{};

    std::optional<SlotPickHost> picks_;
    infra::Tally refusals_{};
    const bool hd_tree_;
};

}
