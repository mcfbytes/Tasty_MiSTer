// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/megadrive/wav_data.h"

#include <cstddef>
#include <string_view>

#include "infra/endian.h"

namespace mister::cores::megadrive::wav {

bool is_data_chunk(ChunkHeader header) noexcept {
    constexpr std::string_view kId{"data"};
    for (std::size_t i = 0; i < kId.size(); ++i) {
        if (static_cast<char>(header[i]) != kId[i])
            return false;
    }
    return true;
}

std::uint32_t declared_size(ChunkHeader header) noexcept {
    return infra::load_le<std::uint32_t>(header.subspan(4).first<4>());
}

}
