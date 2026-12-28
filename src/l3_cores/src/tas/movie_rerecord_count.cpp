// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/movie_rerecord_count.h"

#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/parse_int.h"

namespace mister::cores::tas {

std::optional<MovieRerecordCount> rerecord_count(
    std::string_view key,
    std::string_view val
) noexcept {
    if (key != "rerecordCount" && key != "rerecords" && key != "GmvRerecords")
        return std::nullopt;
    if (val.empty() || val.size() > 10)
        return std::nullopt;
    if (const auto count = infra::parse_int<std::uint32_t>(val))
        return MovieRerecordCount{*count};
    return std::nullopt;
}

}
