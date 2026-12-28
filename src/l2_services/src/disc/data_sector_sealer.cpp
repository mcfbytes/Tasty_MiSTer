// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/data_sector_sealer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mister::svc::disc {

namespace {

constexpr std::size_t kModeByteAt = 15;
constexpr std::uint8_t kModeTwo = 2;

constexpr std::uint32_t kEdcPoly = 0xD801'8001u;
constexpr std::size_t kTableEntries = 256;
constexpr unsigned kTableBits = 8;
constexpr unsigned kByteBits = 8;
constexpr std::uint32_t kByteMask = 0xFFu;

constexpr std::array<std::uint32_t, kTableEntries> make_edc_table() noexcept {
    std::array<std::uint32_t, kTableEntries> table{};
    for (std::uint32_t i = 0; i < kTableEntries; ++i) {
        std::uint32_t c = i;
        for (unsigned bit = 0; bit < kTableBits; ++bit)
            c = (c >> 1) ^ ((c & 1u) != 0u ? kEdcPoly : 0u);
        table[i] = c;
    }
    return table;
}

constexpr std::array<std::uint32_t, kTableEntries> kEdcTable = make_edc_table();

constexpr unsigned kFieldPoly = 0x11Du;
constexpr unsigned kTopBit = 0x80u;

struct Field {
    std::array<std::uint8_t, kTableEntries> twice{};
    std::array<std::uint8_t, kTableEntries> third{};
};

constexpr Field make_field() noexcept {
    Field field{};
    for (unsigned i = 0; i < kTableEntries; ++i) {
        const unsigned two = (i << 1) ^ ((i & kTopBit) != 0u ? kFieldPoly : 0u);
        field.twice[i] = static_cast<std::uint8_t>(two);
        field.third[(i ^ two) & kByteMask] = static_cast<std::uint8_t>(i);
    }
    return field;
}

constexpr Field kField = make_field();

struct ParityShape {
    std::size_t codewords;
    std::size_t symbols;
    std::size_t codeword_step;
    std::size_t symbol_step;
    std::size_t parity_at;
};

constexpr std::size_t kParityDataAt = 12;
constexpr ParityShape kParityP{86, 24, 2, 86, 0x81C};
constexpr ParityShape kParityQ{52, 43, 86, 88, 0x8C8};
static_assert(kParityQ.parity_at + 2 * kParityQ.codewords == kRawFrameBytes);
static_assert(kParityP.parity_at + 2 * kParityP.codewords == kParityQ.parity_at);

void write_parity(std::span<std::byte, kRawFrameBytes> sector, const ParityShape& shape) noexcept {
    const std::size_t size = shape.codewords * shape.symbols;
    for (std::size_t word = 0; word < shape.codewords; ++word) {
        std::size_t at = (word >> 1) * shape.codeword_step + (word & 1u);
        std::uint8_t weighted = 0;
        std::uint8_t sum = 0;
        for (std::size_t i = 0; i < shape.symbols; ++i) {
            const auto symbol = std::to_integer<std::uint8_t>(sector[kParityDataAt + at]);
            at += shape.symbol_step;
            if (at >= size)
                at -= size;
            weighted = kField.twice[static_cast<std::uint8_t>(weighted ^ symbol)];
            sum = static_cast<std::uint8_t>(sum ^ symbol);
        }
        const auto scaled = static_cast<std::uint8_t>(kField.twice[weighted] ^ sum);
        const std::uint8_t first = kField.third[scaled];
        sector[shape.parity_at + word] = std::byte{first};
        sector[shape.parity_at + shape.codewords + word] = std::byte{
            static_cast<std::uint8_t>(first ^ sum)
        };
    }
}

}

std::uint32_t DataSectorSealer::checksum(std::span<const std::byte> payload) noexcept {
    std::uint32_t crc = 0;
    for (const std::byte b : payload) {
        crc ^= std::to_integer<std::uint8_t>(b);
        crc = (crc >> kByteBits) ^ kEdcTable[crc & kByteMask];
    }
    return crc;
}

void DataSectorSealer::seal(std::span<std::byte, kRawFrameBytes> sector) const noexcept {
    TASTY_SEAT_BODY(DataSectorSealer);

    if (std::to_integer<std::uint8_t>(sector[kModeByteAt]) == kModeTwo)
        return;
    const std::uint32_t crc = checksum(sector.first(kModeOneEdcSpan));
    for (unsigned i = 0; i < kEdcBytes; ++i) {
        const unsigned shift = kByteBits * i;
        sector[kModeOneEdcSpan + i] = static_cast<std::byte>((crc >> shift) & kByteMask);
    }
    std::ranges::fill(sector.subspan(kModeOneTailFirst), std::byte{0});
}

void DataSectorSealer::seal_with_parity(
    std::span<std::byte, kRawFrameBytes> sector
) const noexcept {
    TASTY_SEAT_BODY(DataSectorSealer);
    if (std::to_integer<std::uint8_t>(sector[kModeByteAt]) == kModeTwo)
        return;
    seal(sector);
    write_parity(sector, kParityP);
    write_parity(sector, kParityQ);
}

}
