// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "svc/blank_region.h"
#include "svc/blank_save.h"
#include "cores/repulse_rule.h"
#include "cores/boot_asset.h"
#include "cores/card_row.h"
#include "cores/config_codec.h"
#include "cores/core_init_step.h"
#include "cores/core_window_decl.h"
#include "cores/file_slot.h"
#include "cores/grant_set.h"
#include "cores/host_bit_row.h"
#include "cores/host_policy.h"
#include "cores/option_row.h"
#include "cores/reset_row.h"
#include "cores/share_row.h"
#include "cores/signature_row.h"
#include "cores/staging_policy.h"
#include "cores/start_rule.h"
#include "cores/types.h"
#include "infra/ascii.h"
#include "infra/prelude.h"
#include "infra/error.h"
#include "proto/sector_floor.h"
#include "proto/select_use.h"
#include "proto/types.h"
#include "reactor/link_decoder_decl.h"
#include "svc/disk_format_row.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/local_time.h"

namespace mister::proto {
struct LbaWindowRow;
}

namespace mister::svc::disc {
class ISectorProgram;
class IDiscRules;
}

namespace mister::proto::link {
class IPadEventImages;
}

namespace mister::proto::user_io {
enum class PollShape : std::uint8_t;
}

namespace mister::cores {

struct ControlSlot;
struct CmosLayout;

using reactor::RoundClaim;
using reactor::LinkDecoderDecl;

enum class CoreKind : std::uint8_t {
    Menu,
    Generic,
    MegaCd,
    PceCd,
    Psx,
    Snes,
    Sgb,
    Arcade,
    Electron,
    AtariSt,
    ThreeDo,
    MegaDrive,
    N64,
    NeoGeo,
    Ao486,
    Pc110,
    Z486,
    Z386,
    Pcxt,
    Tandy1000,
    Pcjr,
    PcxtEga,
    Uneon,
    Saturn,
    Cdi,
    Archie,
    Tk2000,
    Oric,
    MacLc,
    Atari800,
    Atari5200,
    Minimig,
    C64,
    Zx81,
    Amstrad,
    C128,
    AppleII,
    AppleIIgs,
    Msx,
    MacPlus,
    MacQuadra800,
    Pcfx,
    MacLbTwo,
    Pcat286,
    MacPpc7300,
    Count,
};

enum class BlockService : std::uint8_t { Generic, CoreOwn };

template <class T>
struct SizeRow {
    std::uint32_t size_bytes;
    std::uint32_t tolerance;
    T value;
    std::string_view why;
};

template <class T>
constexpr infra::OptRef<const T> size_dispatch(
    std::span<const SizeRow<T>> rows,
    std::uint32_t size
) {
    for (const auto& r : rows) {
        const std::uint32_t lo = r.size_bytes - r.tolerance;
        const std::uint32_t hi = r.size_bytes + r.tolerance;
        if (size >= lo && size <= hi)
            return infra::OptRef<const T>{r.value};
    }
    return {};
}

struct CoreProfile {
    TASTY_SEAT_EXEMPT(const_shared);
    CoreKind kind;
    std::string_view name;
    std::string_view alias{};
    std::string_view rbf;

    std::span<const LinkDecoderDecl> services;

    std::span<const FileSlot> slots;
    std::span<const BootAsset> boot_assets;

    std::span<const BootAsset> start_assets{};

    StartRule start = StartRule::Chain;

    StartPace start_pace = StartPace::Burst;
    std::span<const SignatureRow> signatures;
    svc::BlankSaveSpec blank_save{};

    bool suppress_reset_status_write = false;

    StagingPolicy staging{};

    std::span<const CoreInitStep> init_additions{};

    bool tasty_playable = false;

    proto::SelectUses selects = proto::kStockSelects;

    BlockService block_service = BlockService::Generic;
    std::uint8_t block_drain_budget = 4;

    proto::SectorFloor block_sector_floor{};

    bool suppresses_mgl = false;

    BaudRate default_uart_baud{kDefaultUartBaud};

    std::span<const svc::DiskFormatRow> disk_formats{};

    std::span<const OptionRow> option_rows{};

    std::span<const std::string_view> option_pages{};

    std::span<const CoreWindowDecl> windows{};

    std::span<const HostBitRow> host_bits{};

    bool no_stream_role = false;

    ResetRow reset{};

    StartMount undeclared_start_mount = StartMount::Generic;

    SlotRole undeclared_role = SlotRole::Image;

    HostPolicy host{};

    infra::OptRef<const proto::link::IPadEventImages> pad_images{};

    infra::OptRef<const svc::disc::ISectorProgram> sector_program{};

    infra::OptRef<const svc::disc::IDiscRules> disc_rules{};

    infra::OptRef<const IConfigCodec> config_codec{};

    bool settings_in_startup_slot = false;

    GrantSet grants{};

    std::span<const proto::user_io::PollShape> polls{};

    infra::OptRef<const CmosLayout> cmos{};

    std::span<const proto::LbaWindowRow> lba_windows{};

    std::span<const ControlSlot> control_slots{};

    RepulseRule repulse{};

    std::string_view home_dir{};

    std::chrono::seconds rtc_refresh{};

    os::ZoneReading rtc_zone = os::ZoneReading::Standard;

    proto::FileSize largest_save{};

    std::optional<ShareRow> share{};

    std::span<const IoIndex> savestate_media{};

    std::span<const CardRow> card_rows{};

    std::string_view default_image_ext{};
};

[[nodiscard]] constexpr StartMount start_mount_of(const CoreProfile& p, IoIndex index) {
    return start_mount_of(p.slots, index, p.undeclared_start_mount);
}

[[nodiscard]] constexpr SlotRole role_of(const CoreProfile& p, IoIndex index) {
    return role_of(p.slots, index, p.undeclared_role);
}

[[nodiscard]] constexpr std::span<const svc::DiskFormatRow> disk_formats_of(
    const CoreProfile& p,
    IoIndex index
) {
    return disk_formats_of(p.slots, index, p.disk_formats);
}

[[nodiscard]] Ex<void> assert_services_match_census(
    const CoreProfile& p,
    std::span<const LinkDecoderDecl> census_rows
);

}
