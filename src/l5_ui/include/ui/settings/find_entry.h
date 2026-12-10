// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/fixed_str.h"
#include "infra/seat.h"
#include "ui/settings/setting_query.h"
#include "ui/text_entry_host.h"
#include "ui/transition.h"

namespace mister::ui {

struct PageContext;

class FindEntry final : public ITextEntryHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Text = FixedStr<SettingQuery::Matching::kTextMax, StrFit::Clip>;

    [[nodiscard]] Transition open(PageContext& ctx, std::string_view initial = {});

    Transition on_entered(const TextEntryResult& result) override;

    [[nodiscard]] std::string_view initial() const noexcept { return initial_.view(); }

private:
    Text initial_{};
};

}
