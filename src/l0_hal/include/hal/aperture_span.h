// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "infra/byte_offset.h"

namespace mister::hal {

class ApertureSpan;
class FpgaMemory;
void copy_wide(std::span<std::byte> dst, ApertureSpan src) noexcept;
void copy_wide(ApertureSpan dst, std::span<const std::byte> src) noexcept;

class ApertureSpan {
public:
    [[nodiscard]] std::size_t size() const noexcept { return len_; }

    [[nodiscard]] ApertureSpan sub(infra::ByteOffset at) const;

private:
    friend class FpgaMemory;
    friend void copy_wide(std::span<std::byte> dst, ApertureSpan src) noexcept;
    friend void copy_wide(ApertureSpan dst, std::span<const std::byte> src) noexcept;

    ApertureSpan(std::byte* base, std::size_t len) noexcept : base_(base), len_(len) {}

    std::byte* base_;
    std::size_t len_;
};

}
