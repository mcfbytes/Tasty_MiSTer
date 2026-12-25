// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <type_traits>

#include "cores/config_blob.h"
#include "cores/config_fit.h"
#include "cores/config_slot_rules.h"
#include "cores/types.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::cores {

struct ConfigSlotCount;

class ConfigStem;

inline constexpr std::uint8_t kMaxConfigSlots = 10;

inline constexpr std::size_t kConfigNameChars = 72;
inline constexpr std::size_t kConfigPreviewChars = 48;

inline constexpr std::size_t kMaxConfigValueBytes = 8192;

class IConfigCodec {
public:
    virtual ~IConfigCodec() = default;

    [[nodiscard]] virtual ConfigSlotCount slot_count() const noexcept = 0;

    [[nodiscard]] virtual FixedStr<kConfigNameChars, StrFit::Clip> file_name(
        ConfigStem core,
        ConfigSlot slot
    ) const noexcept = 0;
    [[nodiscard]] virtual ConfigFit fit() const noexcept = 0;

    [[nodiscard]] virtual proto::FileSize value_bytes() const noexcept = 0;

    [[nodiscard]] virtual bool decode(
        ConfigBlob blob,
        std::span<std::byte> value
    ) const noexcept = 0;

    [[nodiscard]] virtual std::span<const std::byte> encode(
        std::span<const std::byte> value,
        std::span<std::byte> dst
    ) const noexcept = 0;

    [[nodiscard]] virtual ConfigSlotRules rules() const noexcept { return {}; }

    [[nodiscard]] virtual FixedStr<kConfigPreviewChars, StrFit::Clip> preview(
        ConfigBlob blob
    ) const noexcept = 0;

protected:
    IConfigCodec() = default;
    IConfigCodec(const IConfigCodec&) = default;
    IConfigCodec& operator=(const IConfigCodec&) = default;
};

template <class C>
    requires std::is_trivially_copyable_v<C>
[[nodiscard]] std::optional<C> decode(std::span<const std::byte> value) noexcept {
    if (value.size() != sizeof(C))
        return std::nullopt;
    C v{};
    std::memcpy(&v, value.data(), sizeof v);
    return v;
}

template <class C>
    requires requires(const C& c, std::span<std::byte, C::kBytes> img) { c.encode(img); }
[[nodiscard]] std::span<const std::byte> encode_config(
    std::span<const std::byte> value,
    std::span<std::byte> dst
) noexcept {
    const std::optional<C> v = decode<C>(value);
    if (!v || dst.size() < C::kBytes)
        return {};
    const std::span<std::byte, C::kBytes> img = dst.first<C::kBytes>();
    v->encode(img);
    return img;
}

}
