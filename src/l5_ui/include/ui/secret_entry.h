// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "ui/text_entry_result.h"

namespace mister::ui {

struct ScrubbingDelete {
    void operator()(TextEntryResult* result) const noexcept {
        scrub(*result);
        std::default_delete<TextEntryResult>{}(result);
    }
};

using SecretEntry = std::unique_ptr<TextEntryResult, ScrubbingDelete>;

[[nodiscard]] inline SecretEntry keep_secret(const TextEntryResult& result) {
    return SecretEntry{std::make_unique<TextEntryResult>(result).release()};
}

}
