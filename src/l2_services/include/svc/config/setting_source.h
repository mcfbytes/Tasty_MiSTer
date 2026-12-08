// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "infra/opt_ref.h"

namespace mister::svc {

struct SettingSource {
    enum class Kind : std::uint8_t {
        Default,
        Global,
        ExactCore,
        PrefixWildcard,
        AnyCore,
        LoadKind,
        VideoSection,
        kCount,
    };

    struct SectionRef {
        std::uint8_t v = 0;

        [[nodiscard]] static constexpr SectionRef at(std::size_t row) noexcept {
            return SectionRef{static_cast<std::uint8_t>(row)};
        }

        [[nodiscard]] constexpr std::size_t row() const noexcept { return v; }

        [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

        template <class T, std::size_t N>
        [[nodiscard]] constexpr infra::OptRef<const T> in(
            const std::array<T, N>& rows
        ) const noexcept {
            if (empty() || v >= N)
                return {};
            return infra::OptRef<const T>{rows[v]};
        }

        friend constexpr bool operator==(SectionRef, SectionRef) = default;
    };

    Kind kind = Kind::Default;
    SectionRef section{};

    [[nodiscard]] constexpr bool is_global_or_default() const noexcept {
        return kind == Kind::Default || kind == Kind::Global;
    }

    friend constexpr bool operator==(SettingSource, SettingSource) = default;
};

}
