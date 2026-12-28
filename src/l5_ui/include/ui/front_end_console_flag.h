// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/link_tx_channel.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/status_view.h"

namespace mister::ui {

class FrontEndConsoleFlag {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr infra::Tally kAckRounds{50};

    struct Screen {
        bool front_end = false;
        bool console = false;
    };

    void round(
        const StatusView& status,
        Screen screen,
        app::LinkTxChannel<SeatTag::Ui>& tx
    ) noexcept;

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    std::optional<bool> console_{};

    bool settled_ = false;

    std::optional<infra::Tally> waited_{};
    infra::Tally refusals_{};
};

}
