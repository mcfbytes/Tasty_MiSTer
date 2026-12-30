// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/connect/connect_request.h"
#include "ui/ask_id.h"
#include "ui/confirm_host.h"
#include "ui/connect_views.h"
#include "ui/hd_plan.h"
#include "ui/hd_slots.h"
#include "ui/row.h"
#include "ui/text_entry_host.h"
#include "ui/text_entry_kind.h"
#include "svc/types.h"

namespace mister::ui {

struct PageContext;

class ConnectSlotPlan : public IHdPlan,
                        public IHdSlots,
                        private IConfirmHost,
                        private ITextEntryHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    ConnectSlotPlan(const ConnectSlotPlan&) = delete;
    ConnectSlotPlan& operator=(const ConnectSlotPlan&) = delete;

    [[nodiscard]] RowCount row_count() const override;
    [[nodiscard]] bool row_shown(RowIndex i, const PageView& at) const override;
    [[nodiscard]] std::optional<RowKey> row_key(RowIndex i) const override;
    [[nodiscard]] app::hd::PageDescription::Row row_describe(
        RowIndex i,
        const PageView& at
    ) const override;
    Transition row_select(RowIndex i, PageCall& at) override;
    Transition row_step(RowIndex i, CycleDir dir, PageCall& at) override;
    [[nodiscard]] std::optional<Transition> row_answer(
        const PopupAnswer& answer,
        PageCall& at
    ) override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

protected:
    explicit ConnectSlotPlan(RowCount slots);

    [[nodiscard]] const ConnectViews& views(const PageView& at) const noexcept;

    bool send(const svc::connect::ConnectRequest& request, PageCall& at);

    Transition ask(
        SlotId slot,
        std::string_view title,
        std::span<const std::string_view> body,
        std::span<const std::string_view> choices,
        RowIndex initial,
        bool replace,
        PageCall& at
    );

    void insert_settings(SlotId before, RowCount count);

    [[nodiscard]] virtual infra::OptRef<IRow> setting_row_(RowIndex) const { return {}; }

    [[nodiscard]] virtual RowView setting_view_(const PageView& at) const {
        return RowView{.at = at};
    }

    [[nodiscard]] virtual RowCx setting_cx_(PageCall& at) { return RowCx{.at = at}; }

    Transition request_text(
        SlotId slot,
        TextEntryKind kind,
        std::string_view title,
        bool replace,
        PageCall& at
    );
    std::string scratch_;

private:
    Transition on_confirm(RowIndex choice, PageCall& at) override;
    Transition on_entered(const TextEntryResult& result, PageCall& at) override;

    struct ConnectRow {
        bool setting = false;
        RowIndex at{};
    };

    [[nodiscard]] std::optional<ConnectRow> listed_(RowIndex i) const;

    std::vector<ConnectRow> order_;
    SlotId asked_ = SlotId::at(RowIndex{});
    AskId confirm_ticket_{};
    AskId entry_ticket_{};
    infra::Tally refusals_{};
};

}
