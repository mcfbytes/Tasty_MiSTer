// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

#include "app/shot_name.h"
#include "app/shot_outcome.h"
#include "app/shot_ticket.h"
#include "app/types.h"
#include "cores/core_folders.h"
#include "infra/ascii.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/seat.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/counter.h"
#include "infra/prelude.h"
#include "infra/xthread/polled.h"

namespace mister::app {

class ScreenshotQueue {
    TASTY_SEAT_MEDIATOR(Ui, Diag);

public:
    static constexpr std::size_t kDepth = 4;
    static constexpr std::size_t kNameMax = 256;

    enum class Format : std::uint8_t { Png, Bmp };

    [[nodiscard]] static constexpr Format format_of(std::string_view ini) noexcept {
        return infra::ieq(ini, "bmp") ? Format::Bmp : Format::Png;
    }

    [[nodiscard]] static constexpr std::string_view extension_of(Format f) noexcept {
        return f == Format::Bmp ? ".bmp" : ".png";
    }

    struct Shot {
        TASTY_SEAT_MEDIATOR(Any, Any);

        FixedStr<kNameMax, StrFit::Clip> path{};
        cores::FolderName folder{};
        CorrelationTag tag{};
        bool scaled = false;
        bool ok = false;
        Format format = Format::Png;

        ShotTicket ticket{};
        ShotVerdict verdict = ShotVerdict::Pending;
        ShotName written{};
    };

    using Chan = xthread::LoanChannel<Shot, kDepth, SeatTag::Ui, SeatTag::Diag>;
    using Pending = Chan::Loan;
    using Job = Chan::Job;

    ScreenshotQueue() noexcept
        : chan_(xthread::Polled{}, xthread::Polled{}),
          ui_(chan_.owner()),
          diag_(chan_.worker()) {}

    [[nodiscard]] Pending arm() noexcept {
        auto p = ui_.acquire();
        if (!p)
            drops_.add(1);
        return p;
    }

    void submit(Pending&& p) noexcept { ui_.send(std::move(p)); }

    [[nodiscard]] Job take() noexcept { return diag_.take(); }

    [[nodiscard]] Pending reap() noexcept { return ui_.reap(); }

    std::uint32_t drops() const noexcept { return drops_.get(); }

    std::uint32_t result_drops() const noexcept { return chan_.breaches(); }

private:
    Chan chan_;
    Chan::Owner ui_;
    Chan::Worker diag_;
    xthread::Counter drops_{};
};

}
