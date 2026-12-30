// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <tuple>

#include "app/api/api_reason.h"
#include "app/event.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/counted_lane.h"
#include "proto/types.h"
#include "svc/mount_refusal.h"

namespace mister::app::api {

struct ApiNotice {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint32_t { Info, Advisory, Refused, MountRefused, kCount };

    struct Info {
        static constexpr Kind kKind = Kind::Info;
        InfoId id = InfoId::None;
    };

    struct Advisory {
        static constexpr Kind kKind = Kind::Advisory;
        Errc why{};
    };

    struct Refused {
        static constexpr Kind kKind = Kind::Refused;
        ApiReason reason = ApiReason::Internal;
    };

    struct MountRefused {
        static constexpr Kind kKind = Kind::MountRefused;
        proto::SlotIndex slot{};
        svc::MountRefusal reason{};
    };

    using Alternatives = std::tuple<Info, Advisory, Refused, MountRefused>;
    static constexpr std::size_t kStore = 4;

    Kind kind = Kind::Info;
    alignas(Kind) std::array<std::byte, kStore> store{};
};

static_assert(infra::MessageSum<ApiNotice> && infra::alternatives_are_total<ApiNotice>());

inline constexpr std::size_t kNoticeDepth = 64;
using ApiNoticeLane = xthread::CountedLane<ApiNotice, kNoticeDepth, SeatTag::Ui, SeatTag::Api>;

[[nodiscard]] constexpr std::optional<std::string_view> text_key_of(InfoId id) noexcept {
    switch (id) {
        case InfoId::None:
        case InfoId::SettingsUnsent:
            return std::nullopt;
        case InfoId::CoreNotFound:
            return "core_not_found";
        case InfoId::CoreLoadFailed:
            return "core_load_failed";
        case InfoId::ImageMountFailed:
            return "image_mount_failed";
        case InfoId::ImageUnmounted:
            return "image_unmounted";
        case InfoId::OptionCleared:
            return "option_cleared";
        case InfoId::SaveWritten:
            return "save_written";
        case InfoId::SaveFailed:
            return "save_failed";
        case InfoId::ScreenshotWritten:
            return "screenshot_written";
        case InfoId::ScreenshotFailed:
            return "screenshot_failed";
        case InfoId::BluetoothUnavailable:
            return "bluetooth_unavailable";
        case InfoId::FbTerminalRequired:
            return "terminal_required";
        case InfoId::CdBiosMissing:
            return "cd_bios_missing";
        case InfoId::RomLoadFailed:
            return "rom_load_failed";
        case InfoId::SavingState:
            return "saving_state";
        case InfoId::UnsupportedCartridge:
            return "unsupported_cartridge";
        case InfoId::MglOptionRefused:
            return "mgl_option_refused";
        case InfoId::DiscNoRestart:
            return "disc_no_restart";
        case InfoId::DiscNoRestartReload:
            return "disc_no_restart_reload";
        case InfoId::CdSaveWritten:
            return "cd_save_written";
        case InfoId::CdSaveLoadFailed:
            return "cd_save_load_failed";
        case InfoId::CdSaveBlocked:
            return "cd_save_blocked";
        case InfoId::CdSaveEraseRefused:
            return "cd_save_erase_refused";
        case InfoId::CdSaveFailed:
            return "cd_save_failed";
        case InfoId::CardCreated:
            return "card_created";
        case InfoId::CardCreateFailed:
            return "card_create_failed";
        case InfoId::CartSaveFailed:
            return "cart_save_failed";
        case InfoId::SavingCartridge:
            return "saving_cartridge";
        case InfoId::CartSaveStalled:
            return "cart_save_stalled";
        case InfoId::CartSaveUnwritten:
            return "cart_save_unwritten";
        case InfoId::SaveNotRead:
            return "save_not_read";
        case InfoId::CheatCodeInvalid:
            return "cheat_code_invalid";
        case InfoId::CheatEngineFailed:
            return "cheat_engine_failed";
        case InfoId::NicUnproven:
            return "nic_unproven";
        case InfoId::NicLinkRefused:
            return "nic_link_refused";
        case InfoId::NicStartFailed:
            return "nic_start_failed";
        case InfoId::NicRomMissing:
            return "nic_rom_missing";
        case InfoId::NicRomBad:
            return "nic_rom_bad";
        case InfoId::NicChanged:
            return "nic_changed";
    }
    return std::nullopt;
}

[[nodiscard]] constexpr std::string_view name(svc::MountRefusal refusal) noexcept {
    using R = svc::MountRefusal;
    switch (refusal) {
        case R::FluxImageOnBlockSlot:
            return "flux_on_block";
        case R::NibbleImageOnBlockSlot:
            return "nibble_on_block";
        case R::SectorOrderContainerOnBlockSlot:
            return "sector_order_on_block";
        case R::DosOrderOnBlockSlot:
            return "dos_order_on_block";
        case R::Inch525FluxOnInch35Slot:
            return "wrong_drive_525";
        case R::Inch35FluxOnInch525Slot:
            return "wrong_drive_35";
        case R::ArchiveUnreadable:
            return "archive_unreadable";
        case R::NotAn800KImage:
            return "not_800k";
        case R::NotA140KImage:
            return "not_140k";
        case R::SourceUnreadable:
            return "source_unreadable";
        case R::ConversionFailed:
            return "conversion_failed";
        case R::SaveNotOpened:
            return "save_not_opened";
        case R::SaveNotBackedUp:
            return "save_not_backed_up";
        case R::kCount:
            break;
    }
    return {};
}

}
