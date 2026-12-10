// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/picture_regs.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <limits>
#include <numeric>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

#include "hal/reg_field.h"
#include "infra/endian.h"

namespace mister::svc::video {

namespace {

constexpr std::size_t kMatDim = 4;
using Components = std::array<float, kMatDim * kMatDim>;

struct Mat4 {
    Components c{};

    [[nodiscard]] constexpr Mat4 then(const Mat4& step) const noexcept {
        Mat4 out{};
        for (std::size_t row = 0; row < kMatDim; ++row) {
            for (std::size_t col = 0; col < kMatDim; ++col) {
                float sum = 0.0f;
                for (std::size_t k = 0; k < kMatDim; ++k)
                    sum += step.c[row * kMatDim + k] * c[k * kMatDim + col];
                out.c[row * kMatDim + col] = sum;
            }
        }
        return out;
    }

    void compress(float limit) noexcept {
        float maximum = 0.0f;
        bool found = false;
        for (const float y : c) {
            if (y > limit) {
                maximum = std::max(maximum, std::abs(y));
                found = true;
            }
        }
        if (!found)
            return;
        for (float& y : c) {
            y /= maximum;
            y *= limit;
        }
    }
};

constexpr Mat4 kFullRange{
    {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}
};
constexpr Mat4 kLimited16To235{
    {0.8583984375f,
     0.0f,
     0.0f,
     0.06250f,
     0.0f,
     0.8583984375f,
     0.0f,
     0.06250f,
     0.0f,
     0.0f,
     0.8583984375f,
     0.06250f,
     0.0f,
     0.0f,
     0.0f,
     1.0f}
};
constexpr Mat4 kLimited16To255{
    {0.93701171875f,
     0.0f,
     0.0f,
     0.06250f,
     0.0f,
     0.93701171875f,
     0.0f,
     0.06250f,
     0.0f,
     0.0f,
     0.93701171875f,
     0.06250f,
     0.0f,
     0.0f,
     0.0f,
     1.0f}
};
constexpr Mat4 kDciP3{
    {0.8225f,
     0.1774f,
     0.0000f,
     0.0f,
     0.0332f,
     0.9669f,
     0.0000f,
     0.0f,
     0.0171f,
     0.0724f,
     0.9108f,
     0.0f,
     0.0f,
     0.0f,
     0.0f,
     1.0f}
};

constexpr float kLumaR = 0.213f;
constexpr float kLumaG = 0.715f;
constexpr float kLumaB = 0.072f;
constexpr float kChromaA = 0.143f;
constexpr float kChromaB = 0.140f;
constexpr float kChromaC = 0.283f;

constexpr float kSatR = 0.3086f;
constexpr float kSatG = 0.6094f;
constexpr float kSatB = 0.0920f;

constexpr float kHalf = 0.5f;
constexpr float kContrastSpan = 2.0f;

constexpr float kCompressLimit = 2.0f;

[[nodiscard]] Mat4 hue_matrix(HueDegrees hue) noexcept {
    const float co = std::cos(hue.radians());
    const float si = std::sin(hue.radians());
    const float m11 = kLumaR + co * (1.0f - kLumaR) + si * (-kLumaR);
    const float m12 = kLumaG + co * (-kLumaG) + si * (-kLumaG);
    const float m13 = kLumaB + co * (-kLumaB) + si * (1.0f - kLumaB);
    const float m21 = kLumaR + co * (-kLumaR) + si * (kChromaA);
    const float m22 = kLumaG + co * (1.0f - kLumaG) + si * (kChromaB);
    const float m23 = kLumaB + co * (-kLumaB) + si * (kChromaC);
    const float m31 = kLumaR + co * (-kLumaR) + si * (-(1.0f - kLumaR));
    const float m32 = kLumaG + co * (-kLumaG) + si * (kLumaG);
    const float m33 = kLumaB + co * (1.0f - kLumaB) + si * (kLumaB);
    return Mat4{
        {m11, m12, m13, 0.0f, m21, m22, m23, 0.0f, m31, m32, m33, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}
    };
}

[[nodiscard]] Mat4 saturation_matrix(infra::Percent saturation) noexcept {
    const float s = saturation.fraction();
    const float sr = (1.0f - s) * kSatR;
    const float sg = (1.0f - s) * kSatG;
    const float sb = (1.0f - s) * kSatB;
    return Mat4{
        {sr + s, sg, sb, 0.0f, sr, sg + s, sb, 0.0f, sr, sg, sb + s, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}
    };
}

[[nodiscard]] Mat4 brightness_contrast_matrix(const ColourControls& k) noexcept {
    const float b = k.brightness.fraction() - kHalf;
    const float c = (k.contrast.fraction() - kHalf) * kContrastSpan + 1.0f;
    const float t = (1.0f - c) * kHalf;
    return Mat4{
        {c, 0.0f, 0.0f, t + b, 0.0f, c, 0.0f, t + b, 0.0f, 0.0f, c, t + b, 0.0f, 0.0f, 0.0f, 1.0f}
    };
}

[[nodiscard]] Mat4 gain_offset_matrix(const GainOffset& g) noexcept {
    return Mat4{
        {g.red.gain,
         0.0f,
         0.0f,
         g.red.offset,
         0.0f,
         g.green.gain,
         0.0f,
         g.green.offset,
         0.0f,
         0.0f,
         g.blue.gain,
         g.blue.offset,
         0.0f,
         0.0f,
         0.0f,
         1.0f}
    };
}

[[nodiscard]] Mat4 colour_chain(
    const ColourControls& k,
    const adv7513::InitOptions& init
) noexcept {
    const Mat4& base = init.hdr == adv7513::HdrMode::DciP3 ? kDciP3 : kFullRange;
    Mat4 csc = base.then(hue_matrix(k.hue))
                   .then(saturation_matrix(k.saturation))
                   .then(brightness_contrast_matrix(k))
                   .then(gain_offset_matrix(k.gain_offset));
    csc.compress(kCompressLimit);
    if (init.hdmi_limited == adv7513::HdmiRange::Limited235)
        csc = csc.then(kLimited16To235);
    if (init.hdmi_limited == adv7513::HdmiRange::Limited255)
        csc = csc.then(kLimited16To255);
    return csc;
}

struct Coefficient {
    std::int16_t v = 0;
    static constexpr float kScale = 2048.0f;

    [[nodiscard]] static Coefficient of(float component) noexcept {
        constexpr float kLow = std::numeric_limits<std::int16_t>::min();
        constexpr float kHigh = std::numeric_limits<std::int16_t>::max();
        const float scaled = component * kScale;
        if (std::isnan(scaled))
            return Coefficient{};
        return Coefficient{static_cast<std::int16_t>(std::clamp(scaled, kLow, kHigh))};
    }

    [[nodiscard]] std::array<std::uint8_t, sizeof(std::int16_t)> be_bytes() const noexcept {
        std::array<std::uint8_t, sizeof(std::int16_t)> out{};
        infra::store_be<std::int16_t>(std::span{out}, v);
        return out;
    }

    [[nodiscard]] std::array<std::uint8_t, sizeof(std::int16_t)> enabled_be_bytes() const noexcept {
        constexpr hal::RegField<std::uint8_t> kHighBits{.lsb = 0, .mask = 0x1F};
        constexpr std::uint8_t kEnableScale = 0xA0;
        std::array<std::uint8_t, sizeof(std::int16_t)> out = be_bytes();
        out.front() = kHighBits.set(kEnableScale, {kHighBits.get(out.front())});
        return out;
    }
};

constexpr std::size_t kCoefficients = 12;
constexpr std::size_t kBytesPerCoefficient = 2;
constexpr std::size_t kClampWrites = 4;
static_assert(kCoefficients * kBytesPerCoefficient + kClampWrites == kCscWrites);

constexpr os::I2cReg kRegCscFirst{0x18};
constexpr os::I2cReg kRegClampFirst{0xC0};

constexpr std::array<std::uint8_t, kCoefficients * kBytesPerCoefficient> kYpbPrBytes{
    0x86, 0xDF, 0x1A, 0x3F, 0x1E, 0xE2, 0x07, 0xE7, 0x04, 0x1C, 0x08, 0x11,
    0x01, 0x91, 0x01, 0x00, 0x1D, 0xAE, 0x1B, 0x73, 0x06, 0xDF, 0x07, 0xE7,
};

struct Clamp {
    std::uint16_t v = 0;

    [[nodiscard]] std::array<std::uint8_t, sizeof(std::uint16_t)> be_bytes() const noexcept {
        std::array<std::uint8_t, sizeof(std::uint16_t)> out{};
        infra::store_be<std::uint16_t>(std::span{out}, v);
        return out;
    }
};

constexpr Clamp kClampFloor{0x000};
constexpr Clamp kClampLimitedFloor{0x100};
constexpr Clamp kClampCeiling{0xFFF};
constexpr Clamp kClampLimitedCeiling{0xEB0};

constexpr std::array<std::uint8_t, 3> kHdrHeader{0x87, 0x01, 0x1A};
constexpr std::size_t kHdrChecksumAt = kHdrHeader.size();

enum class Eotf : std::uint8_t { St2084 = 0x02, Hlg = 0x03 };

[[nodiscard]] constexpr std::uint8_t wire_of(Eotf e) noexcept {
    return std::to_underlying(e);
}

constexpr std::array<std::uint8_t, 17> kHdrStaticBlock{
    0x48,
    0x8a,
    0x08,
    0x39,
    0x34,
    0x21,
    0xaa,
    0x9b,
    0x96,
    0x19,
    0xfc,
    0x08,
    0x13,
    0x3d,
    0x42,
    0x40,
    0x00,
};

constexpr std::array<std::uint8_t, 2> kHdrMinLuminance{0x01, 0x00};

}

GainOffset GainOffset::parse(std::string_view text) noexcept {
    GainOffset out{};
    constexpr std::size_t kValues = 6;
    const std::array<float*, kValues> targets{
        &out.red.gain,
        &out.red.offset,
        &out.green.gain,
        &out.green.offset,
        &out.blue.gain,
        &out.blue.offset
    };
    const char* const last = text.data() + text.size();
    std::string_view rest = text;
    std::size_t target = 0;
    while (!rest.empty() && target < targets.size()) {
        const char ch = rest.front();
        if (ch == ' ' || ch == ',') {
            rest.remove_prefix(1);
            continue;
        }
        const char* first = rest.data();

        if (ch == '+' && rest.size() > 1 && rest[1] != '-' && rest[1] != '+')
            ++first;
        float value = 0.0f;
        const auto [end, ec] = std::from_chars(first, last, value);
        if (end == first) {
            rest.remove_prefix(1);
            continue;
        }
        if (ec == std::errc{})
            *targets[target++] = value;
        rest = std::string_view{end, last};
    }
    return out;
}

CscTable csc_table(const PictureKnobs& knobs, const adv7513::InitOptions& init) noexcept {
    CscTable out{};
    std::size_t n = 0;
    const auto put = [&out, &n](adv7513::RegWrite w) noexcept {
        out[n] = w;
        ++n;
    };

    if (init.ypbpr) {
        for (std::size_t i = 0; i < kYpbPrBytes.size(); ++i) {
            put({kRegCscFirst.plus(i), kYpbPrBytes[i]});
        }
    } else {
        const Mat4 csc = colour_chain(knobs.colour, init);
        for (std::size_t i = 0; i < kCoefficients; ++i) {
            const Coefficient k = Coefficient::of(csc.c[i]);
            const auto [high_byte, low_byte] = i == 0 ? k.enabled_be_bytes() : k.be_bytes();
            const os::I2cReg high = kRegCscFirst.plus(i * kBytesPerCoefficient);
            put({high, high_byte});
            put({high.plus(1), low_byte});
        }
    }

    const bool limited = !init.ypbpr && init.limited();
    const bool limited_235 = !init.ypbpr && init.hdmi_limited == adv7513::HdmiRange::Limited235;
    const Clamp low_clamp = limited ? kClampLimitedFloor : kClampFloor;
    const Clamp high_clamp = limited_235 ? kClampLimitedCeiling : kClampCeiling;
    const auto [floor_high, floor_low] = low_clamp.be_bytes();
    const auto [ceiling_high, ceiling_low] = high_clamp.be_bytes();
    const std::array<std::uint8_t, kClampWrites>
        clamps{floor_high, floor_low, ceiling_high, ceiling_low};
    for (std::size_t i = 0; i < clamps.size(); ++i)
        put({kRegClampFirst.plus(i), clamps[i]});
    return out;
}

std::optional<adv7513::SparePacket> hdr_infoframe(adv7513::HdrMode hdr, HdrLevels levels) noexcept {
    if (hdr == adv7513::HdrMode::Off)
        return std::nullopt;
    std::array<std::uint8_t, adv7513::SparePacket::kMaxBytes> image{};
    std::span<std::uint8_t> rest{image};
    const auto put = [&rest](std::span<const std::uint8_t> bytes) noexcept {
        std::ranges::copy(bytes, rest.begin());
        rest = rest.subspan(bytes.size());
    };
    put(kHdrHeader);

    put(
        std::array{std::uint8_t{}, wire_of(hdr == adv7513::HdrMode::Hlg ? Eotf::Hlg : Eotf::St2084)}
    );
    put(kHdrStaticBlock);
    put(levels.max.le_bytes());
    put(kHdrMinLuminance);
    put(levels.max.le_bytes());
    put(levels.average.le_bytes());
    const std::span<std::uint8_t> packet = std::span{image}.first(image.size() - rest.size());

    packet[kHdrChecksumAt] = std::accumulate(
        packet.begin(),
        packet.end(),
        std::uint8_t{0},
        std::minus<>{}
    );
    return adv7513::SparePacket::of(packet);
}

PictureRegs picture_regs(const PictureKnobs& knobs, const adv7513::InitOptions& init) noexcept {
    return PictureRegs{
        .csc = csc_table(knobs, init),
        .hdr = hdr_infoframe(init.hdr, knobs.hdr_levels)
    };
}

}
