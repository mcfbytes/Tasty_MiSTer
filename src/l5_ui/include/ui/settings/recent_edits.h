// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/config/ini_edit.h"
#include "ui/types.h"

namespace mister::ui {

class RecentEdits {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr RowCount kHeld{10};

    struct Entry {
        svc::IniEdit made{};
        svc::IniEdit undo{};
    };

    void note(const Entry& edit) noexcept;

    [[nodiscard]] std::span<const Entry> newest_first() const noexcept;

    [[nodiscard]] infra::OptRef<const Entry> find(RowIndex at) const noexcept;

    [[nodiscard]] std::optional<svc::IniEdit> take_undo(RowIndex at) noexcept;

private:
    infra::IndexedArray<Entry, kHeld.v, RowIndex> held_{};
    RowCount count_{};
};

}
