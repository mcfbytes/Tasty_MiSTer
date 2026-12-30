// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/byte_count.h"
#include "infra/byte_view.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/span_cut.h"
#include "proto/block_geometry.h"
#include "proto/types.h"
#include "svc/blank_region.h"

namespace mister::svc {

struct BlankSaveSpec {
    TASTY_SEAT_EXEMPT(const_shared);

    static constexpr proto::BlockSize kDefaultLbaBytes{512};

    static constexpr std::byte kErased{0xFF};

    std::byte fill{};
    std::span<const std::byte> header;
    std::span<const BlankRegion> regions{};

    bool generic_ff = false;
    proto::BlockSize lba_bytes = kDefaultLbaBytes;

    infra::ByteCount label{};
    proto::FileSize volume{};

    constexpr bool declared() const noexcept { return !header.empty() || !regions.empty(); }
};

inline constexpr infra::ByteCount kMaxSaveLabel{16};

[[nodiscard]] constexpr bool label_applies(
    const BlankSaveSpec& spec,
    proto::FileSize size
) noexcept {
    return !spec.label.empty() && size.within(proto::FileSize::of(spec.label), spec.volume);
}

[[nodiscard]] constexpr bool opens_with_label(
    const BlankSaveSpec& spec,
    std::span<const std::byte> head
) noexcept {
    return std::ranges::equal(head, infra::affine::first(spec.header, spec.label));
}

inline void render_blank(
    const BlankSaveSpec& spec,
    proto::FileOffset base,
    std::span<std::uint8_t> out
) {
    if (out.empty())
        return;
    std::ranges::fill(infra::byte_cast<std::byte>(out), spec.fill);
    BlankRegion{.block = {}, .within = {}, .bytes = spec.header}
        .paste_into(spec.lba_bytes, base, out);
    for (const BlankRegion& r : spec.regions)
        r.paste_into(spec.lba_bytes, base, out);
}

inline void fill_absent(
    infra::OptRef<const BlankSaveSpec> spec,
    proto::Lba lba,
    std::span<std::uint8_t> out
) noexcept {
    if (spec && spec->declared()) {
        render_blank(*spec, spec->lba_bytes.position_of(lba), out);
        return;
    }
    std::ranges::fill(infra::byte_cast<std::byte>(out), BlankSaveSpec::kErased);
}

[[nodiscard]] constexpr bool is_erased_value(std::byte b) noexcept {
    constexpr std::byte kClearedRam{0x00};
    return b == kClearedRam || b == BlankSaveSpec::kErased;
}

[[nodiscard]] inline bool is_declared_blank(
    const BlankSaveSpec& spec,
    proto::FileOffset base,
    std::span<const std::byte> got
) noexcept {
    std::array<std::uint8_t, proto::kDefaultBlockBytes> rendered{};
    while (!got.empty()) {
        const auto part = std::span(rendered).first(std::min(got.size(), rendered.size()));
        render_blank(spec, base, part);
        if (!std::ranges::equal(infra::byte_cast<const std::byte>(part), got.first(part.size())))
            return false;
        base += proto::FileSize::of(part);
        got = got.subspan(part.size());
    }
    return true;
}

}
