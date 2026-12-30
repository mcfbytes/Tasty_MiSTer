// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/seat.h"
#include "ui/ask_id.h"
#include "ui/settings/setting_query.h"
#include "ui/text_entry_host.h"
#include "ui/transition.h"

namespace mister::ui {

struct PageContext;
struct PageCall;

class FindEntry final : public ITextEntryHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Text = FixedStr<SettingQuery::Matching::kTextMax, StrFit::Clip>;

    [[nodiscard]] Transition open(PageContext& ctx, std::string_view initial = {});

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    Transition on_entered(const TextEntryResult& result, PageCall& at) override;

    [[nodiscard]] std::string_view initial() const noexcept { return initial_.view(); }

private:
    Text initial_{};
    AskId asked_{};
};

}
