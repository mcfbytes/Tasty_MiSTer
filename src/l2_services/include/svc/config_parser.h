// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "svc/config.h"
#include "svc/config_snapshot.h"
#include "svc/parse_error.h"

namespace mister::svc {

struct ParseLog {
    std::uint8_t count = 0;
    ParseError errors[kMaxParseErrors]{};

    [[nodiscard]] bool empty() const noexcept { return count == 0; }
};

struct ParsedConfig {
    ConfigSnapshot value;
    ParseLog log;

    [[nodiscard]] const ConfigValues& values() const noexcept { return value.values(); }
};

namespace config_parser {

struct PassNames {
    std::string_view video_qualified{};
    std::string_view video_unqualified{};
    std::string_view core_name{};

    std::string_view orig_core_name{};

    std::span<const std::string_view> core_sections{};
};

struct PassOutcome {
    bool saw_video_section = false;
    bool used_video_section = false;
};

PassOutcome parse(
    std::string_view text,
    const PassNames& names,
    ConfigBuilder& builder,
    ParseLog& log
);

[[nodiscard]] ParsedConfig parse_two_pass(std::string_view text, const PassNames& names);

[[nodiscard]] ParseLog parse_two_pass(
    std::string_view text,
    const PassNames& names,
    ConfigBuilder& into
);

bool admits(char c);

std::int64_t clamp(const Option& o, std::int64_t v);

SectionMatch match_section(std::string_view header, const PassNames& names);

}

}
