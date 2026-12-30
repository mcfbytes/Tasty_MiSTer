// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "cores/cheat_lookup.h"
#include "cores/config_codec.h"
#include "cores/config_stem.h"
#include "cores/disc_folder_rule.h"
#include "cores/input_sink_id.h"
#include "cores/key_policy.h"
#include "cores/mgl_drives.h"
#include "cores/pause_on_osd.h"
#include "infra/byte_count.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/status_bit.h"
#include "proto/types.h"
#include "svc/input/stick_reach.h"

namespace mister::svc::input {
class IAnalogReshape;
class IStickRouting;
}

namespace mister::cores {

class ISavedMedia {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    struct File {
        FixedStr<kConfigNameChars, StrFit::Clip> name{};
        infra::ByteCount bytes{};
    };

    [[nodiscard]] virtual std::optional<File> file(ConfigStem) const noexcept {
        return std::nullopt;
    }

    [[nodiscard]] virtual std::string media_path(
        std::span<const std::byte> config,
        proto::IoIndex io
    ) const = 0;

protected:
    ~ISavedMedia() = default;
};

enum class HeldNames : std::uint8_t {
    None,
    Images,
    ImagesAndLoads,
};

struct HostPolicy {
    TASTY_SEAT_EXEMPT(const_shared);

    PauseOnOsd pause = PauseOnOsd::Option;

    bool suppress_analog_followup = false;

    infra::OptRef<const svc::input::IAnalogReshape> analog_reshape{};

    infra::OptRef<const svc::input::IStickRouting> stick_routing{};

    svc::input::StickReach stick_reach = svc::input::StickReach::Symmetric;

    bool suppress_stick_dpad = false;

    bool front_end = false;

    std::string_view cue_browse_dir{};

    bool image_rows_no_zip = false;

    CheatLookup cheats{};

    bool forces_gui_f12 = false;

    bool serial_sni = false;

    std::optional<proto::StatusBit> serial_restart_option{};

    InputSinkId input_sink = InputSinkId::None;

    KeyPolicy keys{};

    std::string_view button_names{};

    bool places_picture = false;

    bool shows_own_framebuffer = false;

    MglDrives mgl_drives{};
    HeldNames held_names = HeldNames::None;

    bool image_pick_stays = false;

    bool image_starts_held = false;
    infra::OptRef<const ISavedMedia> saved_media{};

    std::span<const proto::IoIndex> unload_rows{};

    std::span<const proto::IoIndex> boot_image_rows{};

    std::optional<proto::IoIndex> game_file_row{};

    std::optional<DiscFolderRule> disc_folder{};

    std::optional<proto::StatusBit> save_row{};
};

[[nodiscard]] constexpr bool unloads(const HostPolicy& policy, proto::IoIndex index) noexcept {
    for (const proto::IoIndex row : policy.unload_rows)
        if (row == index)
            return true;
    return false;
}

[[nodiscard]] constexpr bool boots_past_bays(
    const HostPolicy& policy,
    proto::IoIndex index
) noexcept {
    for (const proto::IoIndex row : policy.boot_image_rows)
        if (row == index)
            return true;
    return false;
}

inline constexpr HostPolicy kNoHostPolicy{};

[[nodiscard]] constexpr const HostPolicy& policy_of(
    infra::OptRef<const HostPolicy> borrow
) noexcept {
    return borrow ? *borrow : kNoHostPolicy;
}

}
