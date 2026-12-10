// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/find_entry.h"

#include <optional>
#include <type_traits>

#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/page_id.h"
#include "ui/text_entry_kind.h"
#include "ui/text_entry_launch.h"
#include "ui/text_entry_request.h"
#include "ui/text_entry_result.h"

namespace mister::ui {

static_assert(
    std::is_same_v<FindEntry::Text, decltype(TextEntryResult::Search::text)>,
    "the entry's text is the Matching query's text"
);

Transition FindEntry::open(PageContext& ctx, std::string_view initial) {
    TASTY_SEAT_BODY(FindEntry);
    if (!ctx.launches.entry)
        return Transition{};
    (void)initial_.assign(initial);
    const TextEntryRequest request{
        .kind = TextEntryKind::Search,
        .initial = initial_.view(),
        .host = infra::OptRef<ITextEntryHost>{*this}
    };
    return ctx.launches.entry->open(PageId::TextEntry, request);
}

Transition FindEntry::on_entered(const TextEntryResult& result) {
    TASTY_SEAT_BODY(FindEntry);
    const std::optional<TextEntryResult::Search> typed = infra::as<TextEntryResult::Search>(result);
    if (!typed)
        return Transition::pop();
    SettingQuery::Matching found{};
    found.text = typed->text;
    return Transition::replace(PageId::HdSettingsGroup, PageArg{SettingQuery{found}});
}

}
