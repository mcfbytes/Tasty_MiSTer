// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/ask_id.h"
#include "ui/browser_entry.h"
#include "ui/text_entry_result.h"
#include "ui/transition.h"
#include "ui/types.h"

namespace mister::ui {

struct ConfirmAnswer {
    TASTY_SEAT_RESIDENT(Ui);

    AskId ask{};

    std::optional<RowIndex> choice{};
};

class TextAnswer {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit TextAnswer(AskId asked) noexcept : ask(asked) {}

    TextAnswer(TextAnswer&&) noexcept = default;
    TextAnswer(const TextAnswer&) = delete;
    TextAnswer& operator=(const TextAnswer&) = delete;
    TextAnswer& operator=(TextAnswer&&) = delete;

    ~TextAnswer() {
        if (entered)
            scrub(*entered);
    }

    AskId ask;
    std::optional<TextEntryResult> entered{};
};

struct BrowseAnswer {
    TASTY_SEAT_RESIDENT(Ui);

    enum class Verb : std::uint8_t { Picked, Cancel, Eject, Clear };

    AskId ask{};
    Verb verb = Verb::Cancel;

    BrowserEntry entry{};
    std::string path{};
};

struct PopupAnswer {
    TASTY_SEAT_RESIDENT(Ui);

    using Arm = std::variant<ConfirmAnswer, TextAnswer, BrowseAnswer>;
    static_assert(std::variant_size_v<Arm> == 3, "one arm per popup that answers a page");
    Arm arm;

    template <class A>
    [[nodiscard]] infra::OptRef<const A> answering(AskId asked) const noexcept {
        const A* const a = std::get_if<A>(&arm);
        const bool mine = a != nullptr && a->ask && a->ask == asked;
        return infra::opt_ref_of(mine ? a : nullptr);
    }
};

[[nodiscard]] inline Transition unclaimed(const PopupAnswer& answer) noexcept {
    const BrowseAnswer* const b = std::get_if<BrowseAnswer>(&answer.arm);
    const bool stays = b != nullptr
        && (b->verb == BrowseAnswer::Verb::Eject || b->verb == BrowseAnswer::Verb::Clear);
    return stays ? Transition{} : Transition::pop();
}

}
