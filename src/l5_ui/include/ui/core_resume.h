// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/seat.h"
#include "ui/core_place.h"

namespace mister::ui {

class PageStack;

class CoreResume final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spot {
        CorePlace root;
        CorePlace sub;
    };

    void note(PageStack& stack);

    void forget() noexcept { spot_.reset(); }

    [[nodiscard]] std::optional<Spot> under(PageId page) const noexcept;

private:
    std::optional<Spot> spot_;
};

}
