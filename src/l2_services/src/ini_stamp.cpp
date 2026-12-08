// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/ini_stamp.h"

#include "infra/byte_view.h"

namespace mister::svc {

IniStamp IniStamp::of(std::span<const std::byte> bytes) noexcept {
    return IniStamp{
        .size = infra::ByteCount::of(bytes.size()),
        .crc = crc32_extend(Crc32{}, infra::byte_cast<const std::uint8_t>(bytes))
    };
}

}
