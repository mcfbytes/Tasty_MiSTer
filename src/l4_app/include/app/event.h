// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>

#include "app/load_estimate.h"
#include "app/services_view.h"
#include "app/trial.h"
#include "app/types.h"
#include "infra/error.h"
#include "app/ui_request.h"
#include "cores/progress.h"
#include "infra/xthread/counted_lane.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/config/ini_edit.h"
#include "svc/config/setting_id.h"
#include "svc/mount_refusal.h"

namespace mister::app {

enum class InfoId : std::uint8_t {
    None = 0,
    CoreNotFound,
    CoreLoadFailed,
    ImageMountFailed,
    ImageUnmounted,
    OptionCleared,
    SaveWritten,
    SaveFailed,
    ScreenshotWritten,
    ScreenshotFailed,
    BluetoothUnavailable,
    FbTerminalRequired,
    CdBiosMissing,
    RomLoadFailed,
    SavingState,
    UnsupportedCartridge,
    SettingsUnsent,
    MglOptionRefused,

    DiscNoRestart,
    DiscNoRestartReload,

    CdSaveWritten,
    CdSaveLoadFailed,
    CdSaveBlocked,
    CdSaveEraseRefused,
    CdSaveFailed,
    CardCreated,
    CardCreateFailed,
    CartSaveFailed,

    SavingCartridge,
    CartSaveStalled,
    CartSaveUnwritten,
    SaveNotRead,
    CheatCodeInvalid,
    CheatEngineFailed,

    NicUnproven,
    NicLinkRefused,
    NicStartFailed,

    NicRomMissing,
    NicRomBad,
    NicChanged,
};

struct Event {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint8_t {
        CoreLoaded,
        SessionFailed,
        SdActivity,
        InfoRequest,
        ProgressUpdate,
        RequestRefused,
        ConfStrOnlySession,
        SessionAdvisory,
        SessionEnded,
        RamImageDeclined,
        RequestDone,
        MountRefused,
        LoadForecast,
        SettingWritten,
        HostEdited,
        TrialAnswered,
        RescueAnswered,
        kCount,
    };
    enum class ConfStrOnlyCause : std::uint8_t { RegistryMiss, NoStorage };

    struct Head {
        infra::ErrorSite site{};
        std::uint8_t pad_[2]{};

        CorrelationTag tag{};
    };

    static constexpr std::size_t kStore = 4;

    struct CoreLoaded {
        static constexpr Kind kKind = Kind::CoreLoaded;
        proto::CoreType type{};
        bool mgl_capable = false;
        bool front_end = false;
    };

    struct SessionFailed {
        static constexpr Kind kKind = Kind::SessionFailed;
        Errc why{};
    };

    struct SdActivity {
        static constexpr Kind kKind = Kind::SdActivity;
        proto::FioIndexByte index{};
    };

    struct InfoRequest {
        static constexpr Kind kKind = Kind::InfoRequest;
        InfoId id = InfoId::None;

        bool api_only = false;
        proto::BindGeneration gen{};
    };

    struct ProgressUpdate {
        static constexpr Kind kKind = Kind::ProgressUpdate;
        cores::Progress progress{};
    };

    struct RequestRefused {
        static constexpr Kind kKind = Kind::RequestRefused;
        UiRequest::Kind which{};
        std::uint8_t pad_ = 0;
        Errc why{};
    };

    struct ConfStrOnlySession {
        static constexpr Kind kKind = Kind::ConfStrOnlySession;
        ConfStrOnlyCause cause{};
    };

    struct SessionAdvisory {
        static constexpr Kind kKind = Kind::SessionAdvisory;
        Errc why{};
    };

    struct SessionEnded {
        static constexpr Kind kKind = Kind::SessionEnded;
    };

    struct RamImageDeclined {
        static constexpr Kind kKind = Kind::RamImageDeclined;

        Errc why{};
    };

    struct RequestDone {
        static constexpr Kind kKind = Kind::RequestDone;
        UiRequest::Kind which{};
    };

    struct MountRefused {
        static constexpr Kind kKind = Kind::MountRefused;
        proto::SlotIndex slot{};
        svc::MountRefusal reason{};
    };

    struct LoadForecast {
        static constexpr Kind kKind = Kind::LoadForecast;
        LoadEstimate estimate{};
    };

    struct SettingWritten {
        static constexpr Kind kKind = Kind::SettingWritten;
        svc::SettingId id{};
        svc::SettingVerdict verdict{};
    };

    struct HostEdited {
        static constexpr Kind kKind = Kind::HostEdited;
        HostEdit edit = HostEdit::Switch;
        ServiceSwitch which = ServiceSwitch::kCount;
        HostEditVerdict verdict = HostEditVerdict::WriteFailed;
    };

    struct TrialAnswered {
        static constexpr Kind kKind = Kind::TrialAnswered;
        svc::SettingId id{};
        TrialAnswer answer{};
    };

    struct RescueAnswered {
        static constexpr Kind kKind = Kind::RescueAnswered;
        RescueAct act{};
        RescueVerdict verdict{};
    };

    using Alternatives = std::tuple<
        CoreLoaded,
        SessionFailed,
        SdActivity,
        InfoRequest,
        ProgressUpdate,
        RequestRefused,
        ConfStrOnlySession,
        SessionAdvisory,
        SessionEnded,
        RamImageDeclined,
        RequestDone,
        MountRefused,
        LoadForecast,
        SettingWritten,
        HostEdited,
        TrialAnswered,
        RescueAnswered>;

    Kind kind = Kind::CoreLoaded;
    std::uint8_t pad_[3]{};
    Head head{};
    alignas(4) std::array<std::byte, kStore> store{};
};

static_assert(
    infra::MessageSum<Event> && infra::HasHead<Event> && infra::alternatives_are_total<Event>()
);
static_assert(
    sizeof(Event) == 16 && alignof(Event) == 4 && sizeof(Event::Head) == 8,
    "16 B: the head at 4, a 4-byte store every alternative fits"
);
static_assert(
    infra::ordinal(Event::Kind::kCount) == 17,
    "Event::Kind changed cardinality: audit the per-kind loss consumers in "
    "firmware/diag_sampler.cpp"
);

enum class Delivery : std::uint8_t {
    Hint,
    Edge,
};

struct DeliveryRow {
    Event::Kind kind;
    Delivery delivery;
};

inline constexpr auto kDeliveryTable = std::to_array<DeliveryRow>({
    {Event::Kind::CoreLoaded, Delivery::Edge},
    {Event::Kind::SessionFailed, Delivery::Edge},
    {Event::Kind::SdActivity, Delivery::Hint},
    {Event::Kind::InfoRequest, Delivery::Edge},
    {Event::Kind::ProgressUpdate, Delivery::Edge},
    {Event::Kind::RequestRefused, Delivery::Edge},
    {Event::Kind::ConfStrOnlySession, Delivery::Edge},
    {Event::Kind::SessionAdvisory, Delivery::Edge},
    {Event::Kind::SessionEnded, Delivery::Edge},
    {Event::Kind::RamImageDeclined, Delivery::Edge},
    {Event::Kind::RequestDone, Delivery::Edge},
    {Event::Kind::MountRefused, Delivery::Edge},
    {Event::Kind::LoadForecast, Delivery::Hint},
    {Event::Kind::SettingWritten, Delivery::Edge},
    {Event::Kind::HostEdited, Delivery::Edge},
    {Event::Kind::TrialAnswered, Delivery::Edge},
    {Event::Kind::RescueAnswered, Delivery::Edge},
});
static_assert(
    infra::rows_are_ordinal(kDeliveryTable),
    "every Event::Kind needs exactly one kDeliveryTable row, at its "
    "own ordinal: a new kind must DECLARE whether it is re-syncable"
);
inline constexpr std::size_t kDeliveryRows = kDeliveryTable.size();

constexpr Delivery delivery_of(Event::Kind k) noexcept {
    const auto idx = infra::ordinal(k);
    return idx < kDeliveryRows ? kDeliveryTable[idx].delivery : Delivery::Edge;
}

template <SeatTag Producer>
using EventQueue = xthread::CountedLane<Event, 256, Producer, SeatTag::Ui>;

template <class L>
[[nodiscard]] constexpr std::uint32_t delivery_losses(const L& losses, Delivery d) noexcept {
    std::uint32_t n = 0;
    for (const DeliveryRow& row : kDeliveryTable) {
        if (row.delivery == d)
            n += losses.of(row.kind);
    }
    return n;
}

}
