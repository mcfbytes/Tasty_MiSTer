// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/decl_rom.h"

#include <bit>
#include <cstdint>

#include "infra/endian.h"

namespace mister::cores::mac {

namespace {

constexpr std::size_t kLengthBack = 16;
constexpr std::size_t kCrcBack = 12;
constexpr std::size_t kPatternBack = 6;
constexpr std::size_t kFormatBlock = 20;
constexpr std::uint32_t kTestPattern = 0x5A93'2BC7;

constexpr std::byte kByteLanes{0x0F};

[[nodiscard]] std::uint32_t field(std::span<const std::byte> image, std::size_t back) noexcept {
    return infra::load_be<std::uint32_t>(
        image.subspan(image.size() - back).first<sizeof(std::uint32_t)>()
    );
}

[[nodiscard]] std::uint32_t checksum(std::span<const std::byte> block) noexcept {
    const std::size_t at = block.size() - kCrcBack;
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < block.size(); ++i) {
        const bool own = i >= at && i < at + sizeof(std::uint32_t);
        sum = std::rotl(sum, 1) + (own ? 0u : std::to_integer<std::uint32_t>(block[i]));
    }
    return sum;
}

}

bool is_declaration_rom(std::span<const std::byte> image) noexcept {
    if (image.size() < kFormatBlock)
        return false;
    const std::size_t length = field(image, kLengthBack);
    if (field(image, kPatternBack) != kTestPattern || image.back() != kByteLanes)
        return false;
    if (length > image.size() || length < kFormatBlock)
        return false;
    return checksum(image.last(length)) == field(image, kCrcBack);
}

}
