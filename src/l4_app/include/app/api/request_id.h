// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <type_traits>

#include "infra/fixed_str.h"
#include "infra/json_in.h"
#include "infra/json_line_out.h"

namespace mister::app::api {

class RequestId {
public:
    static constexpr std::size_t kMaxText = 32;

    constexpr RequestId() noexcept = default;

    [[nodiscard]] static std::optional<RequestId> of(const infra::JsonValue& value) noexcept {
        if (const std::optional<infra::JsonInteger> number = value.integer()) {
            if (*number < infra::JsonInteger{1})
                return std::nullopt;
        } else if (const std::optional<infra::JsonText> text = value.text()) {
            infra::FixedStr<kMaxText + 2, infra::StrFit::Reject> decoded;
            if (!text->decode(decoded) || decoded.size() > kMaxText)
                return std::nullopt;
        } else {
            return std::nullopt;
        }
        RequestId id;
        if (!id.raw_.assign(value.raw()))
            return std::nullopt;
        return id;
    }

    void write(infra::JsonLineOut& out) const noexcept {
        const auto value = infra::read_json(raw_.view());
        if (value) {
            out.echo("id", *value);
        } else {
            out.null("id");
        }
    }

    friend constexpr bool operator==(const RequestId&, const RequestId&) noexcept = default;

private:
    static constexpr std::size_t kEscapeBytes = 6;

    infra::FixedStr<kMaxText * kEscapeBytes + 4, infra::StrFit::Reject> raw_{};
};

static_assert(std::is_trivially_copyable_v<RequestId>, "it rides in a channel slot");

}
