// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "infra/seat.h"
#include "ui/ask_id.h"
#include "ui/text_entry_kind.h"

namespace mister::ui {

struct TextEntryRequest {
    TASTY_SEAT_RESIDENT(Ui);

    TextEntryKind kind = TextEntryKind::Passphrase;
    std::string title{};
    std::string initial{};
    AskId ask{};
};

}
