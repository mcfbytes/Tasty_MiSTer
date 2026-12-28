// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/cart_save_reader.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "cores/ines_header.h"
#include "cores/snes/snes_header_fields.h"
#include "cores/snes/snes_rom.h"
#include "infra/byte_view.h"
#include "proto/types.h"
#include "svc/file.h"

namespace mister::cores {
namespace {

[[nodiscard]] CartSave ines_save(svc::IFile& file) {
    InesHeader head{};
    if (!file.read_exact_at(proto::kFileStart, std::as_writable_bytes(std::span{&head, 1})))
        return CartSave::Unsaid;
    return head.save();
}

constexpr proto::FileSize kSerialField{0x183};
constexpr std::array<std::string_view, 2> kSvpSerials{"MK-1229 ", "G-7001  "};

[[nodiscard]] CartSave mega_drive_save(svc::IFile& file) {
    std::array<char, kSvpSerials.front().size()> serial{};
    if (!file.read_exact_at(
            proto::kFileStart + kSerialField,
            std::as_writable_bytes(std::span{serial})
        ))
        return CartSave::Unsaid;
    const std::string_view got{serial.data(), serial.size()};
    return std::ranges::contains(kSvpSerials, got) ? CartSave::WorkRam : CartSave::Unsaid;
}

[[nodiscard]] CartSave snes_save(svc::IFile& file) {
    const auto size = file.size();
    if (!size)
        return CartSave::Unsaid;
    std::array<std::uint8_t, snes::HeaderFields::kWindowBytes> window{};
    if (!file.read_exact_at(
            snes::header_offset(snes::kLoRomHeader, *size),
            infra::byte_cast<std::byte>(std::span{window})
        ))
        return CartSave::Unsaid;
    const std::optional<snes::HeaderFields> fields = snes::HeaderFields::of(window);

    if (!fields || !fields->resets_into_rom() || !fields->checksum_valid())
        return CartSave::Unsaid;
    return fields->superfx_without_battery() ? CartSave::WorkRam : CartSave::Unsaid;
}

}

CartSave read_cart_save(CartHeader header, svc::IFile& file) {
    switch (header) {
        case CartHeader::None:
            return CartSave::Unsaid;
        case CartHeader::Ines:
            return ines_save(file);
        case CartHeader::MegaDrive:
            return mega_drive_save(file);
        case CartHeader::Snes:
            return snes_save(file);
    }
    return CartSave::Unsaid;
}

}
