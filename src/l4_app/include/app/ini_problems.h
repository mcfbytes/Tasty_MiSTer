// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "infra/decimal_text.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/config/ini_findings.h"
#include "svc/config/ini_stamp.h"
#include "svc/config_parser.h"

namespace mister::app {

struct IniProblems {
    svc::ParseLog log{};
    svc::IniFindings findings{};
    svc::IniStamp stamp{};

    bool unreadable = false;

    [[nodiscard]] bool none() const noexcept {
        return log.empty() && findings.kept().empty() && findings.dropped == 0;
    }

    [[nodiscard]] infra::DecimalText total_text() const noexcept {
        return infra::DecimalText{
            std::size_t{log.count} + findings.kept().size() + std::size_t{findings.dropped}
        };
    }
};

using IniProblemsCell = xthread::Telemetry<IniProblems, SeatTag::Main>;

}
