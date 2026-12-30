// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/vrr.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <optional>

#include "hal/link_halves.h"
#include "hal/reg_field.h"
#include "infra/affine.h"
#include "infra/listed_enum.h"
#include "svc/video/edid_store.h"

namespace mister::svc::video {

namespace {

enum class ExtendedTag : std::uint8_t { VendorVideo = 0x01 };

[[nodiscard]] constexpr std::optional<ExtendedTag> extended_tag_of(std::byte b) noexcept {
    constexpr std::array kAll{ExtendedTag::VendorVideo};
    return infra::listed_enum_of(kAll, std::to_integer<std::uint8_t>(b));
}

constexpr std::array<std::byte, edid::kOuiBytes> kOuiAmd{
    std::byte{0x1A},
    std::byte{0x00},
    std::byte{0x00}
};
constexpr std::array<std::byte, edid::kOuiBytes> kOuiHdmiForum{
    std::byte{0xD8},
    std::byte{0x5D},
    std::byte{0xC4}
};

struct AmdRates {
    std::array<std::byte, 2> version_and_flags{};
    std::byte min_hz{};
    std::byte max_hz{};
};

struct HfVrr {
    std::array<std::byte, 5> before{};
    std::byte vrr{};
    std::byte vrr_max_low{};
};

constexpr hal::RegField<std::uint8_t> kHfVrrMin{.lsb = 0, .mask = 0x3F};
constexpr hal::RegField<std::uint8_t> kHfVrrMaxHigh{.lsb = 6, .mask = 0x03};
constexpr hal::RegField<std::uint16_t> kVrrMaxBits98{.lsb = 8, .mask = 0x03};

constexpr VrrHz kAdvertisedMaxCeiling{62};

constexpr VrrHz kFallbackMin{47};
constexpr VrrHz kFallbackMax{62};

struct DeciHz {
    std::uint32_t v = 0;
    using affine_count = DeciHz;

    [[nodiscard]] static DeciHz of_frame(FabricTicks frame) noexcept {
        return DeciHz{static_cast<std::uint32_t>(kTenSeconds / frame)};
    }

    [[nodiscard]] std::uint32_t whole_hz() const noexcept;
    friend constexpr bool operator==(DeciHz, DeciHz) = default;
    friend constexpr auto operator<=>(DeciHz, DeciHz) = default;

private:
    static constexpr std::chrono::seconds kTenSeconds{10};
};

using infra::affine::operator+;
constexpr DeciHz kOneHz{10};
constexpr DeciHz kFabricBelow{10};
constexpr DeciHz kFabricAbove{19};

std::uint32_t DeciHz::whole_hz() const noexcept {
    return v / kOneHz.v;
}

constexpr std::array<std::uint8_t, kFreeSyncSpdBytes - 2>
    kFreeSyncHead{0x83, 0x01, 0x08, 0x00, 0x1A, 0x00, 0x00, 0x00, 0x00, 0x07};

constexpr std::array<std::uint8_t, kVesaVrrBytes - 3>
    kVesaHead{0x7F, 0xC0, 0x00, 0x40, 0x00, 0x01, 0x00, 0x01, 0x00, 0x04, 0x01};

constexpr std::uint8_t kVesaRateHighBits = 0x00;

constexpr hal::RegField<std::uint32_t> kScalerVfp{.lsb = 0, .mask = 0x0FFF};
constexpr double kHzPerMhz = 1'000'000.0;

template <class Wire>
[[nodiscard]] std::optional<Wire> decode(std::span<const std::byte> p) noexcept {
    if (p.size() < sizeof(Wire))
        return std::nullopt;
    std::array<std::byte, sizeof(Wire)> bytes{};
    std::ranges::copy(p.first(sizeof(Wire)), bytes.begin());
    return std::bit_cast<Wire>(bytes);
}

struct VrrEnds {
    std::optional<VrrHz> min{};
    std::optional<VrrHz> max{};

    [[nodiscard]] std::optional<VrrRange> range() const noexcept {
        if (!min || !max)
            return std::nullopt;
        return VrrRange{.min = *min, .max = *max};
    }
};

void read_vendor_block(std::span<const std::byte> block, VrrCaps& caps) noexcept {
    const std::span<const std::byte> oui = block.first(edid::kOuiBytes);
    const std::span<const std::byte> p = block.subspan(edid::kOuiBytes);
    if (std::ranges::equal(oui, kOuiAmd)) {
        const auto amd = decode<AmdRates>(p);
        if (!amd)
            return;
        const VrrEnds ends{
            .min = VrrHz::of(std::to_integer<std::uint32_t>(amd->min_hz)),
            .max = VrrHz::of_capped(
                std::to_integer<std::uint32_t>(amd->max_hz),
                kAdvertisedMaxCeiling
            )
        };
        if (const auto r = ends.range())
            caps.freesync = r;
    } else if (std::ranges::equal(oui, kOuiHdmiForum)) {
        const auto hf = decode<HfVrr>(p);
        if (!hf)
            return;
        const auto vrr = std::to_integer<std::uint8_t>(hf->vrr);
        const std::uint16_t max_hz = kVrrMaxBits98.set(
            std::to_integer<std::uint16_t>(hf->vrr_max_low),
            {kHfVrrMaxHigh.get(vrr)}
        );
        const VrrEnds ends{
            .min = VrrHz::of(kHfVrrMin.get(vrr)),
            .max = VrrHz::of_capped(max_hz, kAdvertisedMaxCeiling)
        };
        if (const auto r = ends.range())
            caps.vesa = r;
    }
}

void read_cta_block(std::span<const std::byte> cta, VrrCaps& caps) noexcept {
    const auto end = std::to_integer<std::size_t>(cta[edid::kCtaDtdOffsetAt]);
    if (end <= edid::kCtaFirstDataBlock || end > cta.size())
        return;
    const std::span<const std::byte> blocks = cta.first(end);
    std::size_t at = edid::kCtaFirstDataBlock;
    while (at < end) {
        const edid::DataBlockHeader head = edid::DataBlockHeader::of(blocks[at]);
        const std::optional<std::span<const std::byte>> found = head.payload_in(
            blocks.subspan(at + 1)
        );
        if (!found)
            return;
        std::span<const std::byte> payload = *found;
        bool vendor = head.tag() == edid::DataBlockTag::VendorSpecific;
        if (head.tag() == edid::DataBlockTag::Extended && !payload.empty()) {
            vendor = extended_tag_of(payload.front()) == ExtendedTag::VendorVideo;
            payload = payload.subspan(1);
        }
        if (vendor && payload.size() >= edid::kOuiBytes)
            read_vendor_block(payload, caps);
        at += found->size() + 1;
    }
}

[[nodiscard]] std::optional<VrrHz> constrained(DeciHz rate, const VrrKnobs& k) noexcept {
    if (k.refresh_min && k.refresh_min->above(rate.whole_hz()))
        return k.refresh_min;
    if (k.refresh_max && k.refresh_max->below(rate.whole_hz()))
        return k.refresh_max;
    return VrrHz::of(rate.whole_hz());
}

[[nodiscard]] VrrEnds ends_for(
    VrrKind kind,
    const VrrKnobs& k,
    const VrrCaps& caps,
    FabricTicks core_frame
) noexcept {
    if (kind == VrrKind::Fabric) {

        if (core_frame == FabricTicks::zero())
            return {};
        const DeciHz rate = DeciHz::of_frame(core_frame);
        return VrrEnds{
            .min = constrained(infra::affine::saturating_sub(rate, kFabricBelow), k),
            .max = constrained(rate + kFabricAbove, k)
        };
    }

    const std::optional<VrrRange>& sink = kind == VrrKind::FreeSync ? caps.freesync : caps.vesa;
    VrrEnds out{.min = k.refresh_min, .max = k.refresh_max};
    if (!out.min && sink)
        out.min = sink->min;
    if (!out.max && sink)
        out.max = sink->max;
    return out;
}

}

VrrCaps vrr_caps(std::span<const std::byte> edid) noexcept {
    VrrCaps caps{};
    if (edid.size() < edid::kBlockBytes)
        return caps;
    const auto extensions = std::to_integer<std::size_t>(edid[edid::kExtensionCountAt]);
    for (std::size_t i = 1; i <= extensions; ++i) {
        const std::size_t first = i * edid::kBlockBytes;
        if (first + edid::kBlockBytes > edid.size())
            break;
        const std::span<const std::byte> block = edid.subspan(first, edid::kBlockBytes);
        if (edid::extension_tag_of(block.front()) == edid::ExtensionTag::Cta) {
            read_cta_block(block, caps);
        }
    }
    return caps;
}

VrrPlan plan_vrr(const VrrKnobs& k, const VrrCaps& caps, const VrrSituation& at) noexcept {
    if (at.direct_video)
        return {};
    VrrKind kind = VrrKind::None;
    switch (k.mode) {
        case VrrMode::Off:
            return {};
        case VrrMode::Detect:
            if (!at.edid_valid)
                return {};
            if (caps.freesync) {
                kind = VrrKind::FreeSync;
            } else if (caps.vesa) {
                kind = VrrKind::VesaForum;
            }
            break;
        case VrrMode::FreeSync:
            kind = VrrKind::FreeSync;
            break;
        case VrrMode::VesaForum:
            kind = VrrKind::VesaForum;
            break;
        case VrrMode::Fabric:
            kind = VrrKind::Fabric;
            break;
    }
    if (kind == VrrKind::None)
        return {};

    const std::optional<VrrHz> rate = k.vesa_rate ? k.vesa_rate : at.measured_rate;
    if (kind == VrrKind::VesaForum && !rate)
        return {};

    const VrrEnds ends = ends_for(kind, k, caps, at.core_frame);
    VrrPlan plan{
        .kind = kind,
        .range = VrrRange{
            .min = ends.min.value_or(kFallbackMin),
            .max = ends.max.value_or(kFallbackMax)
        }
    };
    if (kind == VrrKind::VesaForum)
        plan.vesa_rate = rate;
    return plan;
}

VrrPackets vrr_packets(const VrrPlan& plan, const Modeline& m) noexcept {
    VrrPackets out{};
    if (plan.kind == VrrKind::FreeSync) {
        std::array<std::uint8_t, kFreeSyncSpdBytes> spd{};
        std::size_t n = 0;
        for (const std::uint8_t b : kFreeSyncHead)
            spd[n++] = b;
        plan.range.min.store_byte(spd[n++]);
        plan.range.max.store_byte(spd[n]);
        out.freesync_spd = spd;
    }
    if (plan.kind == VrrKind::VesaForum && plan.vesa_rate) {
        std::array<std::uint8_t, kVesaVrrBytes> vesa{};
        std::size_t n = 0;
        for (const std::uint8_t b : kVesaHead)
            vesa[n++] = b;

        vesa[n++] = hal::LinkHalves::of(m.v.front_porch).low.low_byte();
        vesa[n++] = kVesaRateHighBits;
        plan.vesa_rate->store_byte(vesa[n]);
        out.vesa_spare = vesa;
    }
    return out;
}

Modeline vrr_stretch(const Modeline& m, VrrRange range) noexcept {
    const std::uint64_t htotal = m.h.total();
    const std::uint64_t vtotal = m.v.total();
    if (htotal == 0 || vtotal == 0 || !range.min.known())
        return m;
    Modeline out = m;

    out.fpix_mhz = static_cast<double>(range.max.per_second(htotal * vtotal)) / kHzPerMhz;
    if (range.min < range.max) {

        out.v.front_porch = range.max.front_porch_slowed_to(range.min, m.v, kScalerVfp.mask);
    }
    return out;
}

}
