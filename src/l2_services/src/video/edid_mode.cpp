// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/edid_mode.h"

#include <algorithm>
#include <array>
#include <bit>

#include "hal/reg_field.h"
#include "infra/endian.h"
#include "svc/types.h"
#include "svc/video/edid_store.h"
#include "svc/video/video_timing.h"

namespace mister::svc::video {

namespace {

constexpr std::array<std::byte, 8> kEdidMagic{
    std::byte{0x00},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0x00}
};

template <std::size_t N>
[[nodiscard]] std::array<std::byte, N> bytes_at(
    std::span<const std::byte> e,
    std::size_t at
) noexcept {
    std::array<std::byte, N> out{};
    if (at < e.size()) {
        const auto latched = e.subspan(at);
        std::ranges::copy(latched.first(std::min(N, latched.size())), out.begin());
    }
    return out;
}

[[nodiscard]] bool header_valid(std::span<const std::byte> e) noexcept {
    return e.size() >= kEdidMagic.size()
        && std::ranges::equal(e.first(kEdidMagic.size()), kEdidMagic);
}

constexpr hal::RegField<std::uint8_t> kUpperNibble{.lsb = 4, .mask = 0x0F};
constexpr hal::RegField<std::uint8_t> kLowerNibble{.lsb = 0, .mask = 0x0F};
constexpr hal::RegField<std::uint8_t> kHFrontHigh{.lsb = 6, .mask = 0x03};
constexpr hal::RegField<std::uint8_t> kHSyncHigh{.lsb = 4, .mask = 0x03};
constexpr hal::RegField<std::uint8_t> kVFrontHigh{.lsb = 2, .mask = 0x03};
constexpr hal::RegField<std::uint8_t> kVSyncHigh{.lsb = 0, .mask = 0x03};
constexpr hal::RegField<std::uint32_t> kAboveByte{.lsb = 8, .mask = 0x0F};
constexpr hal::RegField<std::uint32_t> kAboveNibble{.lsb = 4, .mask = 0x03};
constexpr hal::RegField<std::uint8_t> kInterlaced{.lsb = 7, .mask = 0x01};

constexpr float kMinFpixMhz = 10.f;
constexpr float kKhzPer10kHz = 10.f;
constexpr float kKhzPerMhz = 1000.f;
constexpr float kHzPerMhz = 1000000.f;
constexpr float kMaxFpixMhz = 210.f;
constexpr float kCappedRateHz = 60.f;

[[nodiscard]] std::optional<AxisTiming> within_blanking(
    AxisTiming partial,
    std::uint32_t blank
) noexcept {
    if (partial.active == 0 || partial.front_porch + partial.sync > blank)
        return std::nullopt;
    partial.back_porch = blank - partial.sync - partial.front_porch;
    return partial;
}

constexpr std::size_t kFirstDtdAt = 0x36;

struct DtdBytes {
    std::array<std::byte, 2> clock_10khz{};
    std::byte h_active_low{};
    std::byte h_blank_low{};
    std::byte h_high{};
    std::byte v_active_low{};
    std::byte v_blank_low{};
    std::byte v_high{};
    std::byte h_front_low{};
    std::byte h_sync_low{};
    std::byte v_front_sync_low{};
    std::byte porch_sync_high{};
    std::array<std::byte, 5> size_and_border{};
    std::byte flags{};

    [[nodiscard]] static DtdBytes of(std::span<const std::byte> e) noexcept {
        return std::bit_cast<DtdBytes>(bytes_at<sizeof(DtdBytes)>(e, kFirstDtdAt));
    }

    [[nodiscard]] float fpix_mhz() const noexcept {
        const auto units = infra::load_le<std::uint16_t>(std::span{clock_10khz});
        return static_cast<float>(units) * kKhzPer10kHz / kKhzPerMhz;
    }

    [[nodiscard]] bool interlaced() const noexcept {
        return kInterlaced.test(std::to_integer<std::uint8_t>(flags));
    }

    [[nodiscard]] std::optional<AxisTiming> h() const noexcept {
        const auto high = std::to_integer<std::uint8_t>(h_high);
        const auto pairs = std::to_integer<std::uint8_t>(porch_sync_high);
        return within_blanking(
            AxisTiming{
                .active = kAboveByte.set(
                    std::to_integer<std::uint32_t>(h_active_low),
                    {kUpperNibble.get(high)}
                ),
                .front_porch = kAboveByte.set(
                    std::to_integer<std::uint32_t>(h_front_low),
                    {kHFrontHigh.get(pairs)}
                ),
                .sync = kAboveByte.set(
                    std::to_integer<std::uint32_t>(h_sync_low),
                    {kHSyncHigh.get(pairs)}
                )
            },
            kAboveByte.set(std::to_integer<std::uint32_t>(h_blank_low), {kLowerNibble.get(high)})
        );
    }

    [[nodiscard]] std::optional<AxisTiming> v() const noexcept {
        const auto high = std::to_integer<std::uint8_t>(v_high);
        const auto front_sync = std::to_integer<std::uint8_t>(v_front_sync_low);
        const auto pairs = std::to_integer<std::uint8_t>(porch_sync_high);
        return within_blanking(
            AxisTiming{
                .active = kAboveByte.set(
                    std::to_integer<std::uint32_t>(v_active_low),
                    {kUpperNibble.get(high)}
                ),
                .front_porch = kAboveNibble
                                   .set(kUpperNibble.get(front_sync), {kVFrontHigh.get(pairs)}),
                .sync = kAboveNibble.set(kLowerNibble.get(front_sync), {kVSyncHigh.get(pairs)})
            },
            kAboveByte.set(std::to_integer<std::uint32_t>(v_blank_low), {kLowerNibble.get(high)})
        );
    }
};

struct CtaHead {
    std::byte tag{};
    std::byte revision{};
    std::byte dtd_offset{};
    std::byte features{};
};

constexpr std::byte kCtaRevision3{3};
constexpr hal::RegField<std::uint8_t> kBasicAudio{.lsb = 6, .mask = 0x01};

[[nodiscard]] bool clock_usable(std::span<const std::byte> e) noexcept {
    return header_valid(e) && DtdBytes::of(e).fpix_mhz() >= kMinFpixMhz;
}

struct Descriptor {
    AxisTiming h{};
    AxisTiming v{};
};

[[nodiscard]] std::optional<Descriptor> progressive(std::span<const std::byte> e) noexcept {
    const DtdBytes dtd = DtdBytes::of(e);
    if (!clock_usable(e) || dtd.interlaced())
        return std::nullopt;
    const auto h = dtd.h();
    const auto v = dtd.v();
    if (!h || !v)
        return std::nullopt;
    return Descriptor{.h = *h, .v = *v};
}

}

std::optional<Modeline> edid_preferred_mode(std::span<const std::byte> edid) noexcept {
    const PresetMode& widest = kPreset2048x1536.in(vmodes());
    const auto d = progressive(edid);
    if (!d || d->h.active > widest.h.active)
        return std::nullopt;

    const float fpix = DtdBytes::of(edid).fpix_mhz();
    const float htotal = static_cast<float>(d->h.total());
    const float vtotal = static_cast<float>(d->v.total());
    const double rate = static_cast<double>(fpix)
        * static_cast<double>(kHzPerMhz)
        / static_cast<double>(d->h.total() * d->v.total());

    Modeline m{};
    m.h = d->h;
    m.v = d->v;
    m.fpix_mhz = static_cast<double>(fpix);
    if (fpix > kMaxFpixMhz) {

        if (d->h.active == widest.h.active && d->v.active == widest.v.active) {
            m = video_timing::preset_modeline(widest);
        } else {
            const float capped = kCappedRateHz * htotal * vtotal / kHzPerMhz;
            if (!(rate > static_cast<double>(kCappedRateHz)) || capped > kMaxFpixMhz) {
                return std::nullopt;
            }
            m.fpix_mhz = static_cast<double>(capped);
        }
    }
    m.rb = rb_byte(ReducedBlanking::OnIfClockHigh);
    return m;
}

std::optional<EdidSink> edid_sink(std::span<const std::byte> edid) noexcept {
    if (!clock_usable(edid))
        return std::nullopt;
    const auto head = std::bit_cast<CtaHead>(bytes_at<sizeof(CtaHead)>(edid, edid::kBlockBytes));
    const bool hdmi = edid::extension_tag_of(head.tag) == edid::ExtensionTag::Cta
        && head.revision == kCtaRevision3
        && kBasicAudio.test(std::to_integer<std::uint8_t>(head.features));
    return hdmi ? EdidSink::Hdmi : EdidSink::Dvi;
}

bool edid_full_hd(std::span<const std::byte> edid) noexcept {
    const auto d = progressive(edid);
    return d && d->h.active >= kPreset1080p60.in(vmodes()).h.active;
}

}
