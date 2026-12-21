// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>

#include "app/cmd_line.h"
#include "app/cmd_verb_sink.h"
#include "infra/fixed_str.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "infra/unique_fd.h"

namespace mister::app {

inline constexpr const char* kCmdFifoPath = "/dev/MiSTer_cmd";

struct CmdFifoStats {
    infra::Tally reads{};
    infra::Tally lines{};
    infra::Tally unrouted{};
    infra::Tally unrecognised{};
};

using CmdFifoCell = xthread::Telemetry<CmdFifoStats, SeatTag::Ui>;

class CmdFifo {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::size_t kPathMax = 108;

    [[nodiscard]] static Ex<CmdFifo> open(const char* path, ICmdVerbSink& route);

    ~CmdFifo();
    CmdFifo(CmdFifo&&) noexcept;
    CmdFifo& operator=(CmdFifo&&) noexcept;
    CmdFifo(const CmdFifo&) = delete;
    CmdFifo& operator=(const CmdFifo&) = delete;

    int fd() const noexcept { return fd_.get(); }

    std::string_view path() const noexcept;

    [[nodiscard]] Ex<unsigned> service();

    infra::Tally routed() const noexcept { return routed_; }

    using Stats = CmdFifoStats;

    [[nodiscard]] Stats stats() const noexcept { return cell_.sample().value; }

    [[nodiscard]] const CmdFifoCell& stats_cell() const noexcept { return cell_; }

    std::string_view last_unrecognised() const noexcept;

private:
    CmdFifo(UniqueFd fd, std::string_view path, ICmdVerbSink& route) noexcept;

    UniqueFd fd_;

    FixedStr<kPathMax, StrFit::Reject> path_{};
    FixedStr<kCmdLineMax, StrFit::Clip> last_bad_{};
    Stats stats_{};

    CmdFifoCell cell_{};
    std::reference_wrapper<ICmdVerbSink> route_;
    infra::Tally routed_{};
};

}
