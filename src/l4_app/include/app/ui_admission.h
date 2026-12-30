// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "app/ui_request.h"
#include "infra/message_sum.h"

namespace mister::app {

enum class UiTarget : std::uint8_t { Owner, Saves, HostEdits, Scripts, Live };

struct UiAdmission {

    enum class Scope : std::uint8_t { None, Session, LiveSession };

    enum class Refusal : std::uint8_t { Answer, FileAsk };

    UiRequest::Kind kind;
    bool gate_switch = false;
    bool gate_load = false;
    Scope scoped = Scope::None;
    Refusal refuse_via = Refusal::Answer;
    bool bespoke = false;
    UiTarget target = UiTarget::Owner;
};

inline constexpr auto kUiAdmission = [] {
    using K = UiRequest::Kind;
    constexpr auto kSession = UiAdmission::Scope::Session;
    constexpr auto kLive = UiAdmission::Scope::LiveSession;
    constexpr auto kSaves = UiTarget::Saves;
    constexpr auto kHost = UiTarget::HostEdits;
    constexpr auto kScripts = UiTarget::Scripts;
    constexpr auto kLiveStore = UiTarget::Live;
    return std::to_array<UiAdmission>({
        {.kind = K::LoadCore},
        {.kind = K::SaveConfig, .target = kSaves},
        {.kind = K::SaveDips, .gate_switch = true, .gate_load = true, .target = kSaves},
        {.kind = K::SaveCoreConfig,
         .gate_switch = true,
         .gate_load = true,
         .scoped = kSession,
         .target = kSaves},
        {.kind = K::LoadCoreConfig, .gate_switch = true, .gate_load = true, .scoped = kSession},
        {.kind = K::LoadFile, .gate_switch = true, .gate_load = true},
        {.kind = K::MountImage, .gate_switch = true, .gate_load = true, .scoped = kSession},
        {.kind = K::UnmountImage, .gate_switch = true, .gate_load = true, .scoped = kSession},
        {.kind = K::ResetCore, .bespoke = true},
        {.kind = K::Reboot},
        {.kind = K::LoadFileByDigit, .gate_switch = true, .gate_load = true},
        {.kind = K::LoadRamImage,
         .gate_switch = true,
         .gate_load = true,
         .scoped = kLive,
         .refuse_via = UiAdmission::Refusal::FileAsk},
        {.kind = K::SdramDetected},
        {.kind = K::SwitchIni},
        {.kind = K::SetIniKey},

        {.kind = K::SetServiceSwitch, .target = kHost},
        {.kind = K::SetTimeZone, .target = kHost},
        {.kind = K::SetStorageDevice, .gate_switch = true, .target = kHost},
        {.kind = K::ReadServices, .target = kHost},

        {.kind = K::TrialSetting, .target = kLiveStore},
        {.kind = K::TrialEnd, .target = kLiveStore},
        {.kind = K::Rescue},

        {.kind = K::ResetCoreDefaults,
         .gate_switch = true,
         .gate_load = true,
         .scoped = kSession,
         .target = kSaves},

        {.kind = K::RunScript, .gate_switch = true, .gate_load = true, .target = kScripts},
        {.kind = K::StopScript, .target = kScripts},

        {.kind = K::SetNicLink, .gate_switch = true, .gate_load = true, .scoped = kSession},

        {.kind = K::SetUart, .gate_switch = true, .gate_load = true, .scoped = kSession},
        {.kind = K::MglOptions},

        {.kind = K::CheckStorage, .gate_switch = true, .gate_load = true, .target = kScripts},
    });
}();
static_assert(
    infra::rows_are_ordinal(kUiAdmission),
    "kUiAdmission is one row per UiRequest kind, in ordinal order"
);

consteval bool bespoke_rows_are_bare(const decltype(kUiAdmission)& rows) {
    for (const UiAdmission& r : rows)
        if (r.bespoke
            && (r.gate_switch
                || r.gate_load
                || r.scoped != UiAdmission::Scope::None
                || r.refuse_via != UiAdmission::Refusal::Answer))
            return false;
    return true;
}

static_assert(bespoke_rows_are_bare(kUiAdmission), "a bespoke row's columns would be read as law");

consteval bool unscoped_rows_name_no_refusal(const decltype(kUiAdmission)& rows) {
    for (const UiAdmission& r : rows)
        if (r.scoped == UiAdmission::Scope::None && r.refuse_via != UiAdmission::Refusal::Answer)
            return false;
    return true;
}

static_assert(
    unscoped_rows_name_no_refusal(kUiAdmission),
    "refuse_via answers the scope test; a row without one has nothing to answer"
);

consteval bool bespoke_rows_target_the_owner(const decltype(kUiAdmission)& rows) {
    for (const UiAdmission& r : rows)
        if (r.bespoke && r.target != UiTarget::Owner)
            return false;
    return true;
}

static_assert(
    bespoke_rows_target_the_owner(kUiAdmission),
    "a bespoke arm runs in the owner; no sink sees its ask"
);

consteval bool targets(UiRequest::Kind k, UiTarget t) {
    return kUiAdmission[infra::ordinal(k)].target == t;
}

static_assert(
    std::ranges::count(kUiAdmission, UiTarget::Saves, &UiAdmission::target) == 4,
    "exactly four kinds are the saves sink's"
);
static_assert(
    targets(UiRequest::Kind::SaveConfig, UiTarget::Saves)
        && targets(UiRequest::Kind::SaveDips, UiTarget::Saves)
        && targets(UiRequest::Kind::SaveCoreConfig, UiTarget::Saves)
        && targets(UiRequest::Kind::ResetCoreDefaults, UiTarget::Saves),
    "the saves sink takes the three saves and the reset; the INI is SettingsWriter's"
);
static_assert(
    std::ranges::count(kUiAdmission, UiTarget::HostEdits, &UiAdmission::target) == 4,
    "exactly four kinds are the host desk's"
);
static_assert(
    targets(UiRequest::Kind::SetServiceSwitch, UiTarget::HostEdits)
        && targets(UiRequest::Kind::SetTimeZone, UiTarget::HostEdits)
        && targets(UiRequest::Kind::SetStorageDevice, UiTarget::HostEdits)
        && targets(UiRequest::Kind::ReadServices, UiTarget::HostEdits),
    "the host desk takes the three host edits and the re-read"
);
static_assert(
    std::ranges::count(kUiAdmission, UiTarget::Scripts, &UiAdmission::target) == 3,
    "exactly three kinds are the script runner's"
);
static_assert(
    targets(UiRequest::Kind::RunScript, UiTarget::Scripts)
        && targets(UiRequest::Kind::StopScript, UiTarget::Scripts)
        && targets(UiRequest::Kind::CheckStorage, UiTarget::Scripts),
    "the script runner takes the run, the stop and the card check"
);
static_assert(
    std::ranges::count(kUiAdmission, UiTarget::Live, &UiAdmission::target) == 2,
    "exactly two kinds are the live store's"
);
static_assert(
    targets(UiRequest::Kind::TrialSetting, UiTarget::Live)
        && targets(UiRequest::Kind::TrialEnd, UiTarget::Live),
    "the live store takes the trial and its end; Rescue sequences the owner"
);

template <class A>
[[nodiscard]] consteval UiAdmission ui_admission() {
    return kUiAdmission[infra::ordinal(A::kKind)];
}

template <class A, UiTarget T>
concept RoutedTo = requires { A::kKind; } && (ui_admission<A>().target == T);

template <class A>
concept SinkRouted = requires { A::kKind; } && (ui_admission<A>().target != UiTarget::Owner);

}
