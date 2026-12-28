// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/drive_sounds.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <utility>

#include "infra/endian.h"

namespace mister::cores::minimig {
namespace {

constexpr std::string_view kMagic = "DRIVESND";
constexpr std::size_t kRecordHead = 8;
constexpr std::uint16_t kEndMark = 0x8000;
constexpr std::uint16_t kSampleAtMark = 0x8001;
constexpr std::size_t kSample = sizeof(std::uint16_t);

}

void DriveSoundPiece::append(std::uint16_t word) {
    std::array<std::byte, kSample> le{};
    infra::store_le<std::uint16_t>(std::span<std::byte, kSample>{le}, word);
    bytes.insert(bytes.end(), le.begin(), le.end());
}

std::vector<DriveSoundPiece> drive_sound_pieces(std::span<const std::byte> file) {
    const std::size_t size = file.size();
    if (size <= 2 * kRecordHead || size > kDriveSoundFileMost)
        return {};
    if (std::memcmp(file.data(), kMagic.data(), kMagic.size()) != 0)
        return {};
    std::vector<DriveSoundPiece> out;
    for (std::size_t n = 0; n < kDriveSoundCount; ++n) {
        DriveSoundPiece mark{.at = n * kDriveSoundSlot, .bytes = {}};
        mark.append(kEndMark);
        out.push_back(std::move(mark));
    }
    for (std::size_t o = kMagic.size(); o + kRecordHead <= size;) {
        const std::uint32_t slot = infra::load_be<std::uint32_t>(file.subspan(o).first<4>());
        const std::uint32_t length = infra::load_be<std::uint32_t>(file.subspan(o + 4).first<4>());
        o += kRecordHead;
        if (length == 0)
            break;
        if (slot < kDriveSoundCount) {
            const std::size_t samples = std::min(
                {std::size_t{length} / kSample, (size - o) / kSample, kDriveSoundSlot / kSample - 1}
            );
            DriveSoundPiece sound{.at = slot * kDriveSoundSlot, .bytes = {}};
            sound.bytes.reserve((samples + 1) * kSample);
            for (std::size_t i = 0; i < samples; ++i) {
                const std::uint16_t x = infra::load_be<std::uint16_t>(
                    file.subspan(o + kSample * i).first<kSample>()
                );
                sound.append(x == kEndMark ? kSampleAtMark : x);
            }
            sound.append(kEndMark);
            out.push_back(std::move(sound));
        }
        if (length > size - o)
            break;
        o += length;
    }
    return out;
}

}
