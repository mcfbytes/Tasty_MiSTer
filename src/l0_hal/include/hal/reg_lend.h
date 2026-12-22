// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>

#include "hal/types.h"
#include "infra/seat.h"
#include "os/map_length.h"

namespace mister::hal {
template <class Layout>
class RegisterWindow;
class ReachLend;
}

namespace mister::hal::reg {

class Block;

class Lend {

public:
    Lend() = default;

    [[nodiscard]] static Lend over(std::span<std::uint32_t> words) noexcept {
        if (words.empty())
            return Lend{};
        return Lend(reinterpret_cast<volatile std::byte*>(words.data()), words.size_bytes());
    }

    [[nodiscard]] bool lent() const noexcept { return base_ != nullptr; }

    [[nodiscard]] std::size_t size() const noexcept { return len_; }

    [[nodiscard]] Lend first(std::size_t n) const noexcept {
        return Lend(base_, n < len_ ? n : len_);
    }

    [[nodiscard]] Lend within(LwOffset at, LwExtent n) const noexcept {
        const std::optional<os::MapLength> rest = os::MapLength{len_}.less(at.byte_offset());
        if (base_ == nullptr || !rest || n.map_length() > *rest)
            return Lend{};
        return Lend(n.map_length().over(at.byte_offset().into(base_)));
    }

private:
    friend class Block;
    friend class hal::ReachLend;
    template <class Layout>
    friend class hal::RegisterWindow;

    Lend(volatile std::byte* base, std::size_t len) noexcept : base_(base), len_(len) {}

    explicit Lend(std::span<volatile std::byte> bytes) noexcept
        : base_(bytes.data()),
          len_(bytes.size()) {}

    volatile std::byte* base_ = nullptr;
    std::size_t len_ = 0;
};

static_assert(std::is_trivially_copyable_v<Lend>);

}
