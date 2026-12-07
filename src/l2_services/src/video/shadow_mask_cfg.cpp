// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/shadow_mask_cfg.h"

namespace mister::svc::video {

std::string_view label(ShadowMaskMode m) noexcept {
    switch (m) {
        case ShadowMaskMode::None:
            return "None";
        case ShadowMaskMode::X1:
            return "1x";
        case ShadowMaskMode::X2:
            return "2x";
        case ShadowMaskMode::X1Rotated:
            return "1x Rotated";
        case ShadowMaskMode::X2Rotated:
            return "2x Rotated";
    }
    return "None";
}

ShadowMaskCfgBlob encode_shadow_mask_cfg(const ShadowMaskCfg& cfg) noexcept {
    ShadowMaskCfgBlob blob{};
    write_named_record(blob, mode_byte(cfg.mode), cfg.file.view());
    return blob;
}

std::optional<ShadowMaskCfg> decode_shadow_mask_cfg(std::span<const std::byte> blob) noexcept {
    if (blob.empty())
        return std::nullopt;
    ShadowMaskCfg cfg{};
    if (const auto mode = shadow_mask_mode_of(blob.front()))
        cfg.mode = *mode;
    (void)cfg.file.assign(config_record_name(blob));
    return cfg;
}

}
