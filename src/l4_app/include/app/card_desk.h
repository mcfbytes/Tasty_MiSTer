// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/path_text.h"
#include "app/remembered_path.h"
#include "cores/card_row.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/card_writer.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class CardDesk final {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr unsigned kNames = 99;

    explicit CardDesk(const svc::Vfs& vfs) noexcept : vfs_(vfs), card_(vfs) {}

    struct Naming {
        std::string_view folder{};
        std::string_view name{};
    };

    [[nodiscard]] Ex<PathText> make(const cores::CardRow& row, const Naming& names);

    [[nodiscard]] Ex<void> remember(
        const RememberedStem& stem,
        proto::FileRowId row,
        std::string_view path
    );

private:
    const svc::Vfs& vfs_;
    svc::CardWriter card_;
};

}
