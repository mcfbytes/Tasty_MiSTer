// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <expected>
#include <string_view>

#include "infra/byte_count.h"
#include "infra/json_check.h"
#include "infra/json_elements.h"
#include "infra/json_lex.h"
#include "infra/json_members.h"
#include "infra/json_value.h"
#include "infra/utf8_seq.h"

namespace mister::infra {

inline constexpr ByteCount kJsonMaxLine{8192};
inline constexpr ByteCount kJsonMaxServerLine{16384};

inline constexpr std::size_t kJsonMaxDepth = 4;
inline constexpr std::size_t kJsonMaxServerDepth = 6;

template <JsonSide kFrom = JsonSide::Client>
std::expected<JsonValue, JsonRefusal> read_json(std::string_view line) noexcept {
    constexpr bool kServer = kFrom == JsonSide::Server;
    constexpr ByteCount kLongest = kServer ? kJsonMaxServerLine : kJsonMaxLine;
    constexpr std::size_t kDeepest = kServer ? kJsonMaxServerDepth : kJsonMaxDepth;
    if (ByteCount{line.size()} > kLongest)
        return std::unexpected(JsonRefusal::TooLong);
    if (!utf8_valid(line))
        return std::unexpected(JsonRefusal::Utf8);
    const std::expected<void, JsonRefusal> checked = detail::json_check<kDeepest>(line);
    if (!checked)
        return std::unexpected(checked.error());
    return JsonValue{detail::json_value_at(detail::json_skip_space(line))};
}

}
