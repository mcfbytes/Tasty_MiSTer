// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/mgl_option.h"

namespace mister::app {

struct MglOptionsId {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr bool none() const noexcept { return v == 0; }

    [[nodiscard]] constexpr MglOptionsId next() const noexcept {
        return MglOptionsId{static_cast<std::uint8_t>(v == 0xFF ? 1u : v + 1u)};
    }

    friend constexpr bool operator==(MglOptionsId, MglOptionsId) = default;
};

using MglFolder = infra::FixedStr<164, infra::StrFit::Reject>;

class MglOptionList {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kMax = 16;
    static constexpr std::size_t kChars = 960;

    [[nodiscard]] bool add(const proto::MglOptionText& option) noexcept {
        const std::string_view name = cut_(option.name);
        const std::string_view value = cut_(option.value);
        const std::string_view page = cut_(option.page);
        const std::size_t need = name.size() + value.size() + page.size() + 3u;
        if (count_ >= kMax || need > kChars - used_)
            return false;
        put_(name);
        put_(value);
        put_(page);
        if (option.only_default)
            defaults_ = static_cast<std::uint16_t>(defaults_ | (1u << count_));
        ++count_;
        return true;
    }

    [[nodiscard]] bool empty() const noexcept { return count_ == 0; }

    template <class F>
    void for_each(F&& f) const {
        const std::string_view all{pool_.data(), used_};
        std::size_t at = 0;
        const auto take = [&all, &at]() noexcept {
            const std::size_t end = all.find('\0', at);
            const std::string_view s = all.substr(at, end - at);
            at = end + 1u;
            return s;
        };
        for (unsigned i = 0; i < count_; ++i) {
            proto::MglOptionText option{};
            option.name = take();
            option.value = take();
            option.page = take();
            option.only_default = (defaults_ & (1u << i)) != 0u;
            f(option);
        }
    }

private:
    [[nodiscard]] static std::string_view cut_(std::string_view s) noexcept {
        return s.substr(0, s.find('\0'));
    }

    void put_(std::string_view s) noexcept {
        for (const char c : s)
            pool_[used_++] = c;
        pool_[used_++] = '\0';
    }

    std::uint16_t defaults_ = 0;
    std::uint16_t used_ = 0;
    std::uint8_t count_ = 0;
    std::uint8_t pad_ = 0;
    std::array<char, kChars> pool_{};
};

static_assert(sizeof(MglOptionList) == MglOptionList::kChars + 6);

}
