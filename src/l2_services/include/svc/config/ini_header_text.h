// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string_view>

#include "infra/fixed_str.h"

namespace mister::svc {

class IniHeaderText {
public:
    [[nodiscard]] static IniHeaderText of(std::string_view bytes) noexcept;

    [[nodiscard]] std::string_view kept() const& noexcept { return text_.view(); }

    std::string_view kept() const&& = delete;

    [[nodiscard]] std::string_view name() const& noexcept;
    std::string_view name() const&& = delete;

private:
    static constexpr std::size_t kKeptMax = 1023;
    infra::FixedStr<kKeptMax + 1, infra::StrFit::Clip> text_{};
};

}
