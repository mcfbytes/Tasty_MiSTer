// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>

#include "app/card_check.h"
#include "app/core_scope.h"
#include "app/core_name.h"
#include "app/mgl_options.h"
#include "app/xml_kind.h"
#include "app/path_text.h"
#include "app/services_view.h"
#include "app/trial.h"
#include "app/types.h"
#include "app/uart_binding.h"
#include "app/uart_persist.h"
#include "cores/tas/ram_image_recipe.h"
#include "cores/disc_restart.h"
#include "cores/load_choice.h"
#include "cores/types.h"
#include "infra/fixed_str.h"
#include "infra/message_sum.h"
#include "infra/niche.h"
#include "infra/seat.h"
#include "os/tz_name.h"
#include "proto/link_op.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "svc/config/ini_edit.h"
#include "svc/nic_link.h"

namespace mister::svc {
enum class IniChoice : std::uint8_t;
}

namespace mister::app {

enum class OsdStyle : std::uint8_t { Classic = 0, Hd = 1 };

struct ShownPickWord {
    proto::FioIndexByte byte{};

    struct NichePolicy {
        [[nodiscard]] static constexpr ShownPickWord none() noexcept { return ShownPickWord{}; }

        [[nodiscard]] static constexpr bool is_none(ShownPickWord word) noexcept {
            return word.byte == proto::FioIndexByte{};
        }
    };
};

struct UiRequest {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint8_t {
        LoadCore,
        SaveConfig,
        SaveDips,
        SaveCoreConfig,
        LoadCoreConfig,
        LoadFile,
        MountImage,
        UnmountImage,
        ResetCore,
        Reboot,
        LoadFileByDigit,
        LoadRamImage,
        SdramDetected,
        SwitchIni,
        SetIniKey,
        SetServiceSwitch,
        SetTimeZone,
        SetStorageDevice,
        ReadServices,
        TrialSetting,
        TrialEnd,
        Rescue,
        ResetCoreDefaults,
        RunScript,
        StopScript,
        SetNicLink,
        SetUart,
        MglOptions,
        CheckStorage,
        kCount,
    };

    struct Head {
        CorrelationTag tag{};
    };

    static constexpr std::size_t kStore = kPathMax + 112;

    struct LoadCore {
        static constexpr Kind kKind = Kind::LoadCore;
        PathText path{};
        XmlKind xml = XmlKind::Rbf;

        XmlKind named_by = XmlKind::Rbf;
        CoreName setname{};
        bool setname_same_dir = false;
        MglOptionsId options{};
        std::byte pad_[2]{};
    };

    struct SaveConfig {
        static constexpr Kind kKind = Kind::SaveConfig;
    };

    struct SaveDips {
        static constexpr Kind kKind = Kind::SaveDips;
    };

    struct SaveCoreConfig {
        static constexpr Kind kKind = Kind::SaveCoreConfig;
        cores::ConfigSlot slot{};
        std::byte pad_{};
        CoreScope scope{};
    };

    struct LoadCoreConfig {
        static constexpr Kind kKind = Kind::LoadCoreConfig;
        cores::ConfigSlot slot{};
        std::byte pad_{};
        CoreScope scope{};
    };

    struct LoadFile {
        static constexpr Kind kKind = Kind::LoadFile;
        proto::IoIndex index{};

        cores::LoadChoice choice{};
        proto::ItemOrdinal item{};
        CoreScope scope{};
        PathText path{};
    };

    struct MountImage {
        static constexpr Kind kKind = Kind::MountImage;
        proto::IoIndex index{};

        infra::Niche<ShownPickWord> shown_word{};

        cores::DiscRestart restart = cores::DiscRestart::ByFolder;
        std::byte pad_{};
        CoreScope scope{};
        PathText path{};
    };

    struct UnmountImage {
        static constexpr Kind kKind = Kind::UnmountImage;
        proto::IoIndex index{};

        proto::FileRowKind row = proto::FileRowKind::Mount;
        CoreScope scope{};
    };

    struct ResetCore {
        static constexpr Kind kKind = Kind::ResetCore;
        proto::ResetEdge edge{};
        CoreScope scope{};
        std::byte pad_[2]{};

        proto::LinkOp::WriteStatus select{};
    };

    struct Reboot {
        static constexpr Kind kKind = Kind::Reboot;
    };

    enum class SaveChoice : std::uint8_t { User, ReplayFresh, ReplaySeeded };

    struct LoadFileByDigit {
        static constexpr Kind kKind = Kind::LoadFileByDigit;
        proto::FileSlotDigit digit{};
        SaveChoice save = SaveChoice::User;
        CoreScope scope{};
        PathText path{};
    };

    struct LoadRamImage {
        static constexpr Kind kKind = Kind::LoadRamImage;
        CoreScope scope{};
        std::byte pad_[2]{};
        cores::tas::RamImageRecipe recipe{};
    };

    struct SdramDetected {
        static constexpr Kind kKind = Kind::SdramDetected;
        proto::OsdMask osd_mask{};
    };

    struct SwitchIni {
        static constexpr Kind kKind = Kind::SwitchIni;
        svc::IniChoice ini{};
    };

    struct SetIniKey {
        static constexpr Kind kKind = Kind::SetIniKey;
        svc::IniEdit edit{};
    };

    struct SetServiceSwitch {
        static constexpr Kind kKind = Kind::SetServiceSwitch;
        ServiceSwitch which = ServiceSwitch::kCount;
        SwitchValue value = SwitchValue::Off;
    };

    struct SetTimeZone {
        static constexpr Kind kKind = Kind::SetTimeZone;
        os::TzName zone{};
    };

    struct SetStorageDevice {
        static constexpr Kind kKind = Kind::SetStorageDevice;
        StorageDevice device = StorageDevice::SdCard;
    };

    struct ReadServices {
        static constexpr Kind kKind = Kind::ReadServices;
    };

    struct TrialSetting {
        static constexpr Kind kKind = Kind::TrialSetting;
        svc::IniEdit edit{};
    };

    struct TrialEnd {
        static constexpr Kind kKind = Kind::TrialEnd;
        TrialEndAct end = TrialEndAct::Revert;
    };

    struct Rescue {
        static constexpr Kind kKind = Kind::Rescue;
        RescueAct act = RescueAct::SafePicture;
    };

    struct ResetCoreDefaults {
        static constexpr Kind kKind = Kind::ResetCoreDefaults;
        CoreScope scope{};
    };

    struct RunScript {
        static constexpr Kind kKind = Kind::RunScript;
        PathText path{};
    };

    struct StopScript {
        static constexpr Kind kKind = Kind::StopScript;
        CorrelationTag run{};
    };

    struct SetNicLink {
        static constexpr Kind kKind = Kind::SetNicLink;
        svc::NicLink link = svc::NicLink::Off;
        std::byte pad_{};
        CoreScope scope{};
    };

    enum class UartApply : std::uint8_t { PicksOnly, Enter, Restart };

    struct SetUart {
        static constexpr Kind kKind = Kind::SetUart;
        UartBinding::Picks picks{};
        UartPersist pair{};
        CoreScope scope{};
        UartApply apply = UartApply::PicksOnly;
        std::byte pad_[3]{};
    };

    struct MglOptions {
        static constexpr Kind kKind = Kind::MglOptions;
        MglOptionsId id{};
        std::byte pad_{};
        MglOptionList list{};
        MglFolder folder{};
    };

    struct CheckStorage {
        static constexpr Kind kKind = Kind::CheckStorage;
        CardCheckStep step = CardCheckStep::Status;
        CardChecker checker = CardChecker::None;
        std::byte pad_[2]{};
    };

    using Alternatives = std::tuple<
        LoadCore,
        SaveConfig,
        SaveDips,
        SaveCoreConfig,
        LoadCoreConfig,
        LoadFile,
        MountImage,
        UnmountImage,
        ResetCore,
        Reboot,
        LoadFileByDigit,
        LoadRamImage,
        SdramDetected,
        SwitchIni,
        SetIniKey,
        SetServiceSwitch,
        SetTimeZone,
        SetStorageDevice,
        ReadServices,
        TrialSetting,
        TrialEnd,
        Rescue,
        ResetCoreDefaults,
        RunScript,
        StopScript,
        SetNicLink,
        SetUart,
        MglOptions,
        CheckStorage>;

    Kind kind = Kind::LoadCore;
    std::byte pad_[3]{};
    Head head{};
    alignas(4) std::array<std::byte, kStore> store{};
};

static_assert(
    infra::MessageSum<UiRequest>
    && infra::HasHead<UiRequest>
    && infra::alternatives_are_total<UiRequest>()
);

static_assert(sizeof(UiRequest) == kPathMax + 120, "kind, pad, head and store");
static_assert(
    std::is_trivially_copyable_v<UiRequest>,
    "shape 1 carries no ownership: a pointer here would run a "
    "destructor on whichever seat happened to pop it"
);

}
