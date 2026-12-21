// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "infra/inplace_vector.h"
#include "infra/seat.h"
#include "ui/focus_key.h"
#include "ui/page_id.h"
#include "ui/types.h"
#include "infra/tally.h"

namespace mister::ui {

class HdFocusMemory final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::size_t kEntries = 16;

    struct Focus {
        RowIndex row{};
        std::optional<RowKey> key{};
    };

    [[nodiscard]] std::optional<Focus> recall(FocusKey key) const noexcept;

    void remember(FocusKey key, Focus focus) noexcept;
    void clear() noexcept;

    std::size_t size() const noexcept { return entries_.size(); }

    infra::Tally evictions() const noexcept { return evictions_; }

private:
    struct Entry {
        FocusKey key{};
        Focus focus{};

        [[nodiscard]] bool matches(FocusKey other) const noexcept { return key == other; }
    };

    [[nodiscard]] static constexpr std::size_t next_entry(std::size_t entry) noexcept {
        return (entry + 1u) % kEntries;
    }

    infra::InplaceVector<Entry, kEntries> entries_{};
    std::size_t oldest_ = 0;
    infra::Tally evictions_{};
};

}
