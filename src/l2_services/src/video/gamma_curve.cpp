// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/gamma_curve.h"

#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/stock_scan.h"
#include "svc/text_lines.h"

namespace mister::svc::video {

namespace {

struct ScannedLevel {
    int v = 0;

    [[nodiscard]] constexpr std::byte low_byte() const noexcept {
        return static_cast<std::byte>(v);
    }
};
}

GammaCfgBlob encode_gamma_cfg(const GammaCfg& cfg) noexcept {
    GammaCfgBlob blob{};
    write_named_record(blob, cfg.enabled ? std::byte{1} : std::byte{0}, cfg.curve.view());
    return blob;
}

std::optional<GammaCfg> decode_gamma_cfg(std::span<const std::byte> blob) noexcept {
    if (blob.empty())
        return std::nullopt;
    GammaCfg cfg{};
    const std::uint8_t enable = std::to_integer<std::uint8_t>(blob.front());
    if (enable > 1)
        return cfg;
    cfg.enabled = enable == 1;
    (void)cfg.curve.assign(config_record_name(blob));
    return cfg;
}

GammaCurve parse_gamma_curve(std::string_view text) {
    GammaCurve curve{};
    TextLines cursor{text};
    while (const std::optional<std::string_view> line = cursor.next()) {
        GammaEntryLevels levels{};
        auto& [red, green, blue] = levels;
        const std::size_t n = infra::stock_scan::scan_i32s(*line, ',', levels);
        if (n == 1) {
            green = red;
            blue = red;
        } else if (n != levels.size()) {
            continue;
        }
        for (const int level : levels)
            curve.storage.push_back(curve.entries.word(ScannedLevel{level}.low_byte()));
        curve.entries = curve.entries.next();
        if (curve.entries == kGammaMaxEntries)
            break;
    }
    return curve;
}

}
