// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "infra/enum_set.h"
#include "infra/error.h"
#include "infra/ordinal_rows.h"
#include "infra/tally.h"
#include "infra/xthread/pause_gen.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/deadline.h"
#include "proto/types.h"

namespace mister::app::phase {

struct Idle {};

struct Asked {
    proto::BindGeneration gen;
};

struct Parking {
    proto::BindGeneration gen;
};

struct Programming {
    proto::BindGeneration gen;
    bool loaded = false;
};

struct AwaitIdentity {
    proto::BindGeneration gen;
    std::uint32_t tries = 0;
    std::optional<os::Deadline> bound{};
};

struct AwaitConfStr {
    proto::BindGeneration gen;
    bool loaded = false;
    std::optional<os::Deadline> bound{};
};

struct Building {
    proto::BindGeneration gen;
    proto::BindGeneration conf_gen;
    std::optional<os::Deadline> bound{};
};

struct Tail {
    proto::BindGeneration gen;
    proto::BindGeneration conf_gen;
};

struct Up {
    proto::BindGeneration gen;
    proto::BindGeneration conf_gen;
};

struct Refused {
    proto::BindGeneration gen;
    Errc why = Errc::negotiation;
    bool front_end = false;
    bool by_bridge = false;
};

using Stage = std::variant<
    Idle,
    Asked,
    Parking,
    Programming,
    AwaitIdentity,
    AwaitConfStr,
    Building,
    Tail,
    Up,
    Refused>;

struct Recovering {
    proto::BindGeneration gen;
    Stage under{};
};

struct Rebooting {
    bool cold = true;
    Stage under{};
};

using Arm = std::variant<
    Idle,
    Asked,
    Parking,
    Programming,
    AwaitIdentity,
    AwaitConfStr,
    Building,
    Tail,
    Up,
    Refused,
    Recovering,
    Rebooting>;

enum class PhaseKind : std::uint8_t {
    Idle,
    Asked,
    Parking,
    Programming,
    AwaitIdentity,
    AwaitConfStr,
    Building,
    Tail,
    Up,
    Refused,
    Recovering,
    Rebooting,
    kCount
};
inline constexpr std::size_t kPhases = static_cast<std::size_t>(PhaseKind::kCount);
static_assert(std::variant_size_v<Arm> == kPhases);

template <PhaseKind K, class T>
inline constexpr bool
    kArmIs = std::is_same_v<std::variant_alternative_t<static_cast<std::size_t>(K), Arm>, T>;
static_assert(
    kArmIs<PhaseKind::Idle, Idle>
    && kArmIs<PhaseKind::Asked, Asked>
    && kArmIs<PhaseKind::Parking, Parking>
    && kArmIs<PhaseKind::Programming, Programming>
    && kArmIs<PhaseKind::AwaitIdentity, AwaitIdentity>
    && kArmIs<PhaseKind::AwaitConfStr, AwaitConfStr>
    && kArmIs<PhaseKind::Building, Building>
    && kArmIs<PhaseKind::Tail, Tail>
    && kArmIs<PhaseKind::Up, Up>
    && kArmIs<PhaseKind::Refused, Refused>
    && kArmIs<PhaseKind::Recovering, Recovering>
    && kArmIs<PhaseKind::Rebooting, Rebooting>
);

[[nodiscard]] constexpr PhaseKind kind(const Arm& p) noexcept {
    return static_cast<PhaseKind>(p.index());
}

inline constexpr std::size_t kStages = std::variant_size_v<Stage>;
static_assert(kStages == static_cast<std::size_t>(PhaseKind::Recovering));

[[nodiscard]] constexpr PhaseKind kind(const Stage& s) noexcept {
    return static_cast<PhaseKind>(s.index());
}
template <class T>
inline constexpr bool kOverlay = std::is_same_v<T, Recovering> || std::is_same_v<T, Rebooting>;

struct PhaseName {
    PhaseKind kind;
    std::string_view text;
};

inline constexpr std::array<PhaseName, kPhases> kPhaseNames{{
    {PhaseKind::Idle, "Idle"},
    {PhaseKind::Asked, "Asked"},
    {PhaseKind::Parking, "Parking"},
    {PhaseKind::Programming, "Programming"},
    {PhaseKind::AwaitIdentity, "AwaitIdentity"},
    {PhaseKind::AwaitConfStr, "AwaitConfStr"},
    {PhaseKind::Building, "Building"},
    {PhaseKind::Tail, "Tail"},
    {PhaseKind::Up, "Up"},
    {PhaseKind::Refused, "Refused"},
    {PhaseKind::Recovering, "Recovering"},
    {PhaseKind::Rebooting, "Rebooting"},
}};
static_assert(
    infra::rows_are_ordinal(kPhaseNames, &PhaseName::kind),
    "one name row per PhaseKind, in enum order"
);

[[nodiscard]] constexpr std::string_view name(PhaseKind k) noexcept {
    return kPhaseNames[static_cast<std::size_t>(k)].text;
}

enum class Stimulus : std::uint8_t {
    LoadCore,
    FrontEnd,
    RecoveryAsk,
    ParkPushed,
    ParkComplete,
    PauseExpired,
    ProgramOk,
    ProgramFailed,
    BootLoad,
    BootApply,
    BootAdopt,
    IdentityMatched,
    IdentitySpent,
    AcceptRefused,
    ConfStrRefused,
    ConfStrAccepted,
    ConfStrUnawaited,
    MakeRefused,
    CoreRefused,
    CoreMade,
    ManifestFailed,
    SessionUp,
    StartRefused,
    BoundExpired,
    BridgeEnded,
    ReadyLost,
    ProbeOk,
    ProbeExhausted,
    Reboot,
    RebootQuiesced,
    PauseWedged,
    ProgramUnlinked,
    AdmissionRefused,
    kCount
};
inline constexpr std::size_t kStimuli = static_cast<std::size_t>(Stimulus::kCount);

struct StimulusName {
    Stimulus kind;
    std::string_view text;
};

inline constexpr std::array<StimulusName, kStimuli> kStimulusNames{{
    {Stimulus::LoadCore, "LoadCore"},
    {Stimulus::FrontEnd, "FrontEnd"},
    {Stimulus::RecoveryAsk, "RecoveryAsk"},
    {Stimulus::ParkPushed, "ParkPushed"},
    {Stimulus::ParkComplete, "ParkComplete"},
    {Stimulus::PauseExpired, "PauseExpired"},
    {Stimulus::ProgramOk, "ProgramOk"},
    {Stimulus::ProgramFailed, "ProgramFailed"},
    {Stimulus::BootLoad, "BootLoad"},
    {Stimulus::BootApply, "BootApply"},
    {Stimulus::BootAdopt, "BootAdopt"},
    {Stimulus::IdentityMatched, "IdentityMatched"},
    {Stimulus::IdentitySpent, "IdentitySpent"},
    {Stimulus::AcceptRefused, "AcceptRefused"},
    {Stimulus::ConfStrRefused, "ConfStrRefused"},
    {Stimulus::ConfStrAccepted, "ConfStrAccepted"},
    {Stimulus::ConfStrUnawaited, "ConfStrUnawaited"},
    {Stimulus::MakeRefused, "MakeRefused"},
    {Stimulus::CoreRefused, "CoreRefused"},
    {Stimulus::CoreMade, "CoreMade"},
    {Stimulus::ManifestFailed, "ManifestFailed"},
    {Stimulus::SessionUp, "SessionUp"},
    {Stimulus::StartRefused, "StartRefused"},
    {Stimulus::BoundExpired, "BoundExpired"},
    {Stimulus::BridgeEnded, "BridgeEnded"},
    {Stimulus::ReadyLost, "ReadyLost"},
    {Stimulus::ProbeOk, "ProbeOk"},
    {Stimulus::ProbeExhausted, "ProbeExhausted"},
    {Stimulus::Reboot, "Reboot"},
    {Stimulus::RebootQuiesced, "RebootQuiesced"},
    {Stimulus::PauseWedged, "PauseWedged"},
    {Stimulus::ProgramUnlinked, "ProgramUnlinked"},
    {Stimulus::AdmissionRefused, "AdmissionRefused"},
}};
static_assert(
    infra::rows_are_ordinal(kStimulusNames, &StimulusName::kind),
    "one name row per Stimulus, in enum order"
);

[[nodiscard]] constexpr std::string_view name(Stimulus s) noexcept {
    return kStimulusNames[static_cast<std::size_t>(s)].text;
}

enum class Origin : std::uint8_t { Design, Tree, Tolerance, Refusal };

using PhaseSet = infra::EnumSet<PhaseKind, std::uint16_t>;
static_assert(kPhases <= 16, "one bit per phase");
static_assert(sizeof(PhaseSet) == 2);

[[nodiscard]] consteval PhaseSet of(std::initializer_list<PhaseKind> ks) {
    return PhaseSet::of(ks);
}

inline constexpr PhaseSet kAnyPhase = PhaseSet::all();

[[nodiscard]] consteval PhaseSet all_but(PhaseSet s) {
    return s.complement();
}

struct Row {
    PhaseSet from;
    Stimulus on;
    std::optional<PhaseKind> to;
    Origin origin;
    bool dissolves = false;
};

inline constexpr std::optional<PhaseKind> kHold = std::nullopt;

inline constexpr auto kTransitions = [] {
    using K = PhaseKind;
    using S = Stimulus;
    using O = Origin;
    constexpr PhaseSet rc = of({K::Recovering});
    constexpr PhaseSet rb = of({K::Rebooting});
    constexpr PhaseSet ov = of({K::Recovering, K::Rebooting});
    return std::to_array<Row>({
        {of({K::Idle, K::Up}), S::LoadCore, K::Asked, O::Design},
        {of({K::AwaitConfStr, K::Building, K::Tail, K::Refused}), S::LoadCore, K::Asked, O::Design},
        {rc, S::LoadCore, kHold, O::Tolerance},
        {of({K::Asked, K::Parking, K::Programming, K::AwaitIdentity, K::Rebooting}),
         S::LoadCore,
         kHold,
         O::Refusal},

        {of({K::Refused}), S::FrontEnd, K::Asked, O::Design},
        {rc, S::FrontEnd, kHold, O::Tolerance},
        {all_but(of({K::Refused, K::Recovering})), S::FrontEnd, kHold, O::Refusal},

        {rc, S::RecoveryAsk, K::Recovering, O::Tree},
        {all_but(rc), S::RecoveryAsk, kHold, O::Refusal},

        {of({K::Asked}), S::ParkPushed, K::Parking, O::Design},
        {rc, S::ParkPushed, kHold, O::Tree},
        {all_but(of({K::Asked, K::Recovering})), S::ParkPushed, kHold, O::Refusal},

        {of({K::Parking}), S::ParkComplete, K::Programming, O::Design},
        {rc, S::ParkComplete, kHold, O::Tolerance},
        {all_but(of({K::Parking, K::Recovering})), S::ParkComplete, kHold, O::Refusal},

        {of({K::Parking}), S::PauseExpired, K::Programming, O::Design},
        {rc, S::PauseExpired, kHold, O::Tolerance},
        {all_but(of({K::Parking, K::Recovering})), S::PauseExpired, kHold, O::Refusal},

        {of({K::Parking}), S::PauseWedged, K::Rebooting, O::Design},
        {rc, S::PauseWedged, kHold, O::Tolerance},
        {all_but(of({K::Parking, K::Recovering})), S::PauseWedged, kHold, O::Refusal},

        {of({K::Programming}), S::ProgramOk, K::AwaitIdentity, O::Design},
        {rc, S::ProgramOk, kHold, O::Tolerance},
        {all_but(of({K::Programming, K::Recovering})), S::ProgramOk, kHold, O::Refusal},

        {of({K::Programming}), S::ProgramFailed, K::AwaitConfStr, O::Tree},
        {rc, S::ProgramFailed, kHold, O::Tolerance},
        {all_but(of({K::Programming, K::Recovering})), S::ProgramFailed, kHold, O::Refusal},

        {of({K::Programming}), S::ProgramUnlinked, K::Idle, O::Design},
        {rc, S::ProgramUnlinked, kHold, O::Tolerance},
        {all_but(of({K::Programming, K::Recovering})), S::ProgramUnlinked, kHold, O::Refusal},

        {of({K::Idle, K::Up, K::AwaitConfStr, K::Building, K::Tail, K::Refused, K::Programming}),
         S::AdmissionRefused,
         kHold,
         O::Design},
        {rc, S::AdmissionRefused, kHold, O::Tolerance},
        {of({K::Asked, K::Parking, K::AwaitIdentity, K::Rebooting}),
         S::AdmissionRefused,
         kHold,
         O::Refusal},

        {of({K::Idle}), S::BootLoad, K::Programming, O::Design},
        {ov, S::BootLoad, kHold, O::Tolerance},
        {all_but(of({K::Idle, K::Recovering, K::Rebooting})), S::BootLoad, kHold, O::Refusal},

        {of({K::Programming}), S::BootApply, K::AwaitConfStr, O::Tree},
        {ov, S::BootApply, kHold, O::Tolerance},
        {all_but(of({K::Programming, K::Recovering, K::Rebooting})),
         S::BootApply,
         kHold,
         O::Refusal},

        {of({K::Idle}), S::BootAdopt, K::AwaitConfStr, O::Tree},
        {ov, S::BootAdopt, kHold, O::Tolerance},
        {all_but(of({K::Idle, K::Recovering, K::Rebooting})), S::BootAdopt, kHold, O::Refusal},

        {of({K::AwaitIdentity}), S::IdentityMatched, K::AwaitConfStr, O::Design},
        {rc, S::IdentityMatched, kHold, O::Tolerance},
        {all_but(of({K::AwaitIdentity, K::Recovering})), S::IdentityMatched, kHold, O::Refusal},

        {of({K::AwaitIdentity}), S::IdentitySpent, K::Refused, O::Design},
        {rc, S::IdentitySpent, kHold, O::Tolerance},
        {all_but(of({K::AwaitIdentity, K::Recovering})), S::IdentitySpent, kHold, O::Refusal},

        {of({K::AwaitConfStr}), S::AcceptRefused, K::Refused, O::Tree},
        {rc, S::AcceptRefused, kHold, O::Design},
        {all_but(of({K::AwaitConfStr, K::Recovering})), S::AcceptRefused, kHold, O::Refusal},

        {of({K::AwaitConfStr}), S::ConfStrRefused, K::Refused, O::Tree},
        {rc, S::ConfStrRefused, kHold, O::Design},
        {all_but(of({K::AwaitConfStr, K::Recovering})), S::ConfStrRefused, kHold, O::Refusal},

        {of({K::AwaitConfStr}), S::ConfStrAccepted, K::Building, O::Design},
        {rc, S::ConfStrAccepted, kHold, O::Design},
        {all_but(of({K::AwaitConfStr, K::Recovering})), S::ConfStrAccepted, kHold, O::Refusal},

        {of({K::Idle, K::AwaitConfStr}), S::ConfStrUnawaited, K::Building, O::Tolerance},
        {of({K::AwaitIdentity, K::Building, K::Tail, K::Up, K::Recovering}),
         S::ConfStrUnawaited,
         kHold,
         O::Tolerance},
        {of({K::Asked, K::Parking, K::Programming, K::Refused, K::Rebooting}),
         S::ConfStrUnawaited,
         kHold,
         O::Refusal},

        {of({K::Building}), S::MakeRefused, K::Refused, O::Tree},
        {of({K::AwaitIdentity, K::Tail, K::Up}), S::MakeRefused, K::Refused, O::Tolerance},
        {rc, S::MakeRefused, kHold, O::Design},
        {all_but(of({K::Building, K::AwaitIdentity, K::Tail, K::Up, K::Recovering})),
         S::MakeRefused,
         kHold,
         O::Refusal},

        {of({K::Building}), S::CoreRefused, K::Refused, O::Tree},
        {of({K::Idle, K::AwaitIdentity, K::AwaitConfStr, K::Tail, K::Up}),
         S::CoreRefused,
         K::Refused,
         O::Tolerance},
        {rc, S::CoreRefused, kHold, O::Design},
        {of({K::Asked, K::Parking, K::Programming, K::Refused, K::Rebooting}),
         S::CoreRefused,
         kHold,
         O::Refusal},

        {of({K::Building}), S::CoreMade, K::Tail, O::Design},
        {of({K::Idle, K::Up}), S::CoreMade, K::Tail, O::Tolerance},
        {of({K::AwaitIdentity, K::AwaitConfStr, K::Tail}), S::CoreMade, kHold, O::Tolerance},
        {rc, S::CoreMade, kHold, O::Design},
        {of({K::Asked, K::Parking, K::Programming, K::Refused, K::Rebooting}),
         S::CoreMade,
         kHold,
         O::Refusal},

        {of({K::Tail}), S::ManifestFailed, K::Refused, O::Tree},
        {rc, S::ManifestFailed, kHold, O::Tolerance},
        {all_but(of({K::Tail, K::Recovering})), S::ManifestFailed, kHold, O::Refusal},

        {of({K::Tail}), S::SessionUp, K::Up, O::Design},
        {of({K::AwaitIdentity, K::AwaitConfStr, K::Up}), S::SessionUp, kHold, O::Tolerance},
        {rc, S::SessionUp, kHold, O::Design},
        {of({K::Idle, K::Asked, K::Parking, K::Programming, K::Building, K::Refused, K::Rebooting}),
         S::SessionUp,
         kHold,
         O::Refusal},

        {of({K::AwaitIdentity, K::AwaitConfStr, K::Building, K::Tail}),
         S::StartRefused,
         K::Refused,
         O::Design},
        {of({K::Up}), S::StartRefused, K::Refused, O::Design},
        {of({K::Idle, K::Parking}), S::StartRefused, K::Refused, O::Tolerance},
        {rc, S::StartRefused, kHold, O::Design},
        {of({K::Asked, K::Programming, K::Refused, K::Rebooting}),
         S::StartRefused,
         kHold,
         O::Refusal},

        {of({K::AwaitIdentity, K::AwaitConfStr}), S::BoundExpired, K::Refused, O::Design},
        {of({K::Building}), S::BoundExpired, K::Refused, O::Tree},
        {rc, S::BoundExpired, kHold, O::Design},
        {all_but(of({K::AwaitIdentity, K::AwaitConfStr, K::Building, K::Recovering})),
         S::BoundExpired,
         kHold,
         O::Refusal},

        {of({K::Idle, K::AwaitConfStr, K::Building, K::Tail, K::Up}),
         S::BridgeEnded,
         K::Refused,
         O::Design},
        {rc, S::BridgeEnded, kHold, O::Tolerance},
        {of({K::Asked, K::Parking, K::Programming, K::AwaitIdentity, K::Refused, K::Rebooting}),
         S::BridgeEnded,
         kHold,
         O::Refusal},

        {of({K::Up}), S::ReadyLost, K::Recovering, O::Design},
        {of({K::Idle, K::AwaitConfStr, K::Building, K::Tail, K::Refused}),
         S::ReadyLost,
         K::Recovering,
         O::Design},
        {of({K::Asked, K::Parking, K::Programming, K::AwaitIdentity, K::Recovering, K::Rebooting}),
         S::ReadyLost,
         kHold,
         O::Refusal},

        {of({K::Recovering}), S::ProbeOk, kHold, O::Tree, true},
        {all_but(of({K::Recovering})), S::ProbeOk, kHold, O::Refusal},

        {of({K::Recovering}), S::ProbeExhausted, K::Rebooting, O::Design},
        {rb, S::ProbeExhausted, K::Rebooting, O::Tolerance},
        {all_but(of({K::Recovering, K::Rebooting})), S::ProbeExhausted, kHold, O::Refusal},

        {kAnyPhase, S::Reboot, K::Rebooting, O::Design},

        {rb, S::RebootQuiesced, kHold, O::Design},
        {all_but(rb), S::RebootQuiesced, kHold, O::Refusal},
    });
}();

template <std::size_t N>
[[nodiscard]] consteval bool covers_each_pair_once(const std::array<Row, N>& rows) {
    std::array<std::array<unsigned, kStimuli>, kPhases> seen{};
    for (const Row& r : rows) {
        if (r.from.is_empty() || r.on >= Stimulus::kCount)
            return false;
        if (r.origin == Origin::Refusal && r.to.has_value())
            return false;
        if (r.to && *r.to >= PhaseKind::kCount)
            return false;
        for (std::size_t k = 0; k < kPhases; ++k) {
            if (r.from.contains(static_cast<PhaseKind>(k)))
                ++seen[k][static_cast<std::size_t>(r.on)];
        }
    }
    for (const auto& per_phase : seen) {
        for (const unsigned n : per_phase) {
            if (n != 1)
                return false;
        }
    }
    return true;
}

static_assert(
    covers_each_pair_once(kTransitions),
    "kTransitions names every (phase, stimulus) pair exactly once - a pair with no row "
    "has no defined answer, a pair with two has two"
);

[[nodiscard]] constexpr std::size_t row_index(PhaseKind k, Stimulus s) noexcept {
    for (std::size_t i = 0; i < kTransitions.size(); ++i) {
        if (kTransitions[i].on == s && kTransitions[i].from.contains(k))
            return i;
    }
    return kTransitions.size();
}

struct Facts {
    proto::BindGeneration gen;
    bool loaded = false;
    proto::BindGeneration conf_gen{};
    Errc why = Errc::negotiation;
    bool cold = true;
    std::optional<os::Deadline> bound{};
    bool front_end = false;
    bool by_bridge = false;
    bool standing = false;
};

[[nodiscard]] constexpr Arm make(PhaseKind k, const Facts& f) noexcept {
    switch (k) {
        case PhaseKind::Idle:
            return Idle{};
        case PhaseKind::Asked:
            return Asked{.gen = f.gen};
        case PhaseKind::Parking:
            return Parking{.gen = f.gen};
        case PhaseKind::Programming:
            return Programming{.gen = f.gen, .loaded = f.loaded};
        case PhaseKind::AwaitIdentity:
            return AwaitIdentity{.gen = f.gen, .tries = 0, .bound = f.bound};
        case PhaseKind::AwaitConfStr:
            return AwaitConfStr{.gen = f.gen, .loaded = f.loaded, .bound = f.bound};
        case PhaseKind::Building:
            return Building{.gen = f.gen, .conf_gen = f.conf_gen, .bound = f.bound};
        case PhaseKind::Tail:
            return Tail{.gen = f.gen, .conf_gen = f.conf_gen};
        case PhaseKind::Up:
            return Up{.gen = f.gen, .conf_gen = f.conf_gen};
        case PhaseKind::Refused:
            return Refused{
                .gen = f.gen,
                .why = f.why,
                .front_end = f.front_end,
                .by_bridge = f.by_bridge
            };
        case PhaseKind::Recovering:
            return Recovering{.gen = f.gen, .under = Idle{}};
        case PhaseKind::Rebooting:
            return Rebooting{.cold = f.cold, .under = Idle{}};
        case PhaseKind::kCount:
            break;
    }
    return Idle{};
}

static_assert(
    [] {
        for (std::size_t i = 0; i < kPhases; ++i) {
            const auto k = static_cast<PhaseKind>(i);
            if (kind(make(k, Facts{})) != k)
                return false;
        }
        return true;
    }(),
    "make answers each kind with its own arm"
);

[[nodiscard]] constexpr std::optional<proto::BindGeneration> gen_of(const Arm& p) noexcept {
    using K = PhaseKind;
    switch (kind(p)) {
        case K::Idle:
        case K::Rebooting:
        case K::kCount:
            return std::nullopt;
        case K::Asked:
            return std::get<Asked>(p).gen;
        case K::Parking:
            return std::get<Parking>(p).gen;
        case K::Programming:
            return std::get<Programming>(p).gen;
        case K::AwaitIdentity:
            return std::get<AwaitIdentity>(p).gen;
        case K::AwaitConfStr:
            return std::get<AwaitConfStr>(p).gen;
        case K::Building:
            return std::get<Building>(p).gen;
        case K::Tail:
            return std::get<Tail>(p).gen;
        case K::Up:
            return std::get<Up>(p).gen;
        case K::Refused:
            return std::get<Refused>(p).gen;
        case K::Recovering:
            return std::get<Recovering>(p).gen;
    }
    return std::nullopt;
}
template <class T>
inline constexpr bool kHasGen = requires(T a) { a.gen; };
static_assert(
    []<std::size_t... I>(std::index_sequence<I...>) {
        return (
            (kHasGen<std::variant_alternative_t<I, Arm>>
             == gen_of(Arm{std::in_place_index<I>}).has_value())
            && ...
        );
    }(std::make_index_sequence<kPhases>{}),
    "gen_of reads the generation of every arm that carries one, and of no other"
);

inline constexpr PhaseSet kBounded = PhaseSet::of(
    {PhaseKind::AwaitIdentity, PhaseKind::AwaitConfStr, PhaseKind::Building}
);
template <class T>
inline constexpr bool kHasBound = requires(T a) { a.bound; };
static_assert(
    []<std::size_t... I>(std::index_sequence<I...>) {
        return (
            (kHasBound<std::variant_alternative_t<I, Arm>>
             == kBounded.contains(static_cast<PhaseKind>(I)))
            && ...
        );
    }(std::make_index_sequence<kPhases>{}),
    "kBounded names every arm that carries a bound, and no other"
);

template <class V>
[[nodiscard]] constexpr std::optional<os::Deadline> bound_of(const V& v) noexcept {
    if (const auto* a = std::get_if<AwaitIdentity>(&v))
        return a->bound;
    if (const auto* c = std::get_if<AwaitConfStr>(&v))
        return c->bound;
    if (const auto* b = std::get_if<Building>(&v))
        return b->bound;
    return std::nullopt;
}

template <class V>
[[nodiscard]] constexpr V with_bound(V v, const std::optional<os::Deadline>& due) noexcept {
    if (auto* a = std::get_if<AwaitIdentity>(&v)) {
        a->bound = due;
    } else if (auto* c = std::get_if<AwaitConfStr>(&v)) {
        c->bound = due;
    } else if (auto* b = std::get_if<Building>(&v)) {
        b->bound = due;
    }
    return v;
}

static_assert(
    []<std::size_t... I>(std::index_sequence<I...>) {
        return (
            std::is_same_v<std::variant_alternative_t<I, Stage>, std::variant_alternative_t<I, Arm>>
            && ...
        );
    }(std::make_index_sequence<kStages>{}),
    "Stage is Arm's leading arms, in order"
);

template <class To, class From, std::size_t... I>
[[nodiscard]] constexpr To reindex(const From& v, std::index_sequence<I...>) noexcept {
    To out{};
    ((v.index() == I ? (void)out.template emplace<I>(*std::get_if<I>(&v)) : (void)0), ...);
    return out;
}

[[nodiscard]] constexpr Arm arm_of_stage(const Stage& s) noexcept {
    return reindex<Arm>(s, std::make_index_sequence<kStages>{});
}

[[nodiscard]] constexpr Stage stage_of(const Arm& p) noexcept {
    if (const auto* r = std::get_if<Recovering>(&p))
        return r->under;
    if (const auto* b = std::get_if<Rebooting>(&p))
        return b->under;
    return reindex<Stage>(p, std::make_index_sequence<kStages>{});
}

[[nodiscard]] constexpr Arm with_under(Arm a, const Stage& under) noexcept {
    if (auto* r = std::get_if<Recovering>(&a)) {
        r->under = under;
    } else if (auto* b = std::get_if<Rebooting>(&a)) {
        b->under = under;
    }
    return a;
}
template <class T>
inline constexpr bool kHasUnder = requires(T a) { a.under; };
static_assert(
    []<std::size_t... I>(std::index_sequence<I...>) {
        return (
            (kHasUnder<std::variant_alternative_t<I, Arm>>
             == kOverlay<std::variant_alternative_t<I, Arm>>)
            && ...
        );
    }(std::make_index_sequence<kPhases>{}),
    "the two overlays, and no other arm, carry the stage they interrupt"
);

struct Step {
    Arm next;
    std::size_t row = 0;
};

[[nodiscard]] constexpr Step take_row(const Arm& now, Stimulus s, const Facts& f) noexcept {
    const std::size_t i = row_index(kind(now), s);
    const Row& r = kTransitions[i];
    if (!r.to)
        return Step{.next = now, .row = i};
    Arm next = make(*r.to, f);
    if (kBounded.contains(kind(now)) && kBounded.contains(kind(next)))
        next = with_bound(next, bound_of(now));
    return Step{.next = next, .row = i};
}

[[nodiscard]] constexpr bool overlay_own(Stimulus on) noexcept {
    using S = Stimulus;
    return on == S::ReadyLost
        || on == S::ProbeOk
        || on == S::ProbeExhausted
        || on == S::Reboot
        || on == S::RebootQuiesced;
}

[[nodiscard]] constexpr Stage stage_after(const Stage& s, Stimulus on, const Facts& f) noexcept {
    using S = Stimulus;
    if (overlay_own(on))
        return s;
    const Arm next = take_row(arm_of_stage(s), on == S::RecoveryAsk ? S::LoadCore : on, f).next;
    if (kind(next) >= PhaseKind::Recovering)
        return s;
    return stage_of(next);
}

[[nodiscard]] constexpr Arm dissolved(const Stage& under, const Facts& f) noexcept {
    using K = PhaseKind;
    if (f.standing)
        return make(K::Parking, f);
    if (std::get_if<Refused>(&under) != nullptr || std::get_if<AwaitConfStr>(&under) != nullptr)
        return arm_of_stage(under);
    if (const auto* b = std::get_if<Building>(&under); b != nullptr && b->bound)
        return arm_of_stage(under);
    return make(K::Idle, f);
}

[[nodiscard]] constexpr Step advance(const Arm& now, Stimulus s, const Facts& f) noexcept {
    Step step = take_row(now, s, f);
    if (kTransitions[step.row].dissolves) {
        step.next = dissolved(stage_of(now), f);
        return step;
    }
    const bool moves = kind(now) >= PhaseKind::Recovering
        && kTransitions[step.row].origin != Origin::Refusal;
    const Stage stage = moves ? stage_after(stage_of(now), s, f) : stage_of(now);
    const bool was_overlay = kind(now) >= PhaseKind::Recovering;
    step.next = with_under(step.next, stage);
    if (was_overlay && kind(step.next) == kind(stage))
        step.next = arm_of_stage(stage);
    return step;
}

[[nodiscard]] constexpr Origin judged(const Arm& now, Stimulus on) noexcept {
    const Origin row = kTransitions[row_index(kind(now), on)].origin;
    if (kind(now) < PhaseKind::Recovering || overlay_own(on) || row == Origin::Refusal)
        return row;
    const Stimulus as = on == Stimulus::RecoveryAsk ? Stimulus::LoadCore : on;
    const Origin stage = kTransitions[row_index(kind(stage_of(now)), as)].origin;
    return stage > row ? stage : row;
}

static_assert(
    Origin::Design < Origin::Tree
    && Origin::Tree < Origin::Tolerance
    && Origin::Tolerance < Origin::Refusal
);

[[nodiscard]] constexpr Arm over(PhaseKind o, const Stage& under, const Facts& f) noexcept {
    return with_under(make(o, f), under);
}

enum class Standing : bool { Free, Held };

[[nodiscard]] consteval bool overlay_moves_stage_by_rows(std::size_t pair, Standing held) {
    const bool standing = held == Standing::Held;
    const PhaseKind o = pair < kStages ? PhaseKind::Recovering : PhaseKind::Rebooting;
    const Facts f{.gen = proto::BindGeneration{1}, .loaded = true, .standing = standing};
    Facts own = f;
    own.gen = proto::BindGeneration{2};
    const Stage stage = stage_of(make(static_cast<PhaseKind>(pair % kStages), own));
    const PhaseKind was = kind(stage);
    for (std::size_t i = 0; i < kStimuli; ++i) {
        const auto on = static_cast<Stimulus>(i);
        const Step step = advance(over(o, stage, f), on, f);
        const Row& r = kTransitions[step.row];
        if (r.dissolves) {

            if (o != PhaseKind::Recovering || on != Stimulus::ProbeOk)
                return false;
            const bool restores = was == PhaseKind::Refused
                || was == PhaseKind::AwaitConfStr
                || (was == PhaseKind::Building && bound_of(stage).has_value());
            const PhaseKind want = standing ? PhaseKind::Parking : restores ? was : PhaseKind::Idle;
            if (kind(step.next) != want)
                return false;
            if (!standing && restores && gen_of(step.next) != gen_of(arm_of_stage(stage)))
                return false;
            continue;
        }
        const bool still = kind(step.next) >= PhaseKind::Recovering;
        const PhaseKind now = kind(stage_of(step.next));
        if (overlay_own(on)) {
            if (!still || now != was)
                return false;
            continue;
        }
        if (!still || r.to.value_or(o) != o)
            return false;
        if (r.origin == Origin::Refusal) {
            if (now != was)
                return false;
            continue;
        }
        const Stimulus as = on == Stimulus::RecoveryAsk ? Stimulus::LoadCore : on;
        const PhaseKind by_row = kind(take_row(arm_of_stage(stage), as, f).next);
        if (now != (by_row >= PhaseKind::Recovering ? was : by_row))
            return false;
    }
    return true;
}

template <std::size_t Pair, Standing Held>
inline constexpr bool kOverlayMovesByRows = overlay_moves_stage_by_rows(Pair, Held);
static_assert(
    []<std::size_t... P>(std::index_sequence<P...>) {
        return (
            (kOverlayMovesByRows<P, Standing::Free> && kOverlayMovesByRows<P, Standing::Held>)
            && ...
        );
    }(std::make_index_sequence<2 * kStages>{}),
    "under an overlay a stage moves by its own row, the overlay's own edges leave it be, "
    "and a refusal of the visible arm moves no stage"
);

[[nodiscard]] consteval bool rebooting_refuses_the_start() {
    using S = Stimulus;
    for (std::size_t i = 0; i < kStimuli; ++i) {
        const auto on = static_cast<S>(i);
        if (overlay_own(on) || on == S::BootLoad || on == S::BootApply || on == S::BootAdopt)
            continue;
        if (kTransitions[row_index(PhaseKind::Rebooting, on)].origin != Origin::Refusal)
            return false;
    }
    return kTransitions[row_index(PhaseKind::Rebooting, S::ReadyLost)].origin == Origin::Refusal;
}

static_assert(rebooting_refuses_the_start(), "a reboot owed refuses every start stimulus");

struct SwitchPhase {
    TASTY_SEAT_RESIDENT(Main);

    struct Tally {
        infra::Tally tolerated{};
        infra::Tally misrouted{};
        infra::Tally refused{};
        std::array<std::uint32_t, kTransitions.size()> taken{};
    };

    constexpr SwitchPhase() noexcept = default;

    explicit constexpr SwitchPhase(Arm a) noexcept : now_(std::move(a)) {}

    [[nodiscard]] constexpr const Arm& arm() const noexcept { return now_; }

    [[nodiscard]] constexpr PhaseKind kind() const noexcept {
        return mister::app::phase::kind(now_);
    }

    [[nodiscard]] constexpr const Tally& tally() const noexcept { return tally_; }

    struct Taken {
        Origin origin = Origin::Design;
        PhaseKind at = PhaseKind::Idle;
        PhaseKind under = PhaseKind::Idle;
        std::optional<proto::BindGeneration> gen{};

        [[nodiscard]] constexpr proto::BindGeneration log_gen() const noexcept {
            return gen.value_or(proto::BindGeneration{});
        }
    };

    constexpr Taken take(Stimulus on, const Facts& f) noexcept {
        const Taken t{
            .origin = judged(now_, on),
            .at = mister::app::phase::kind(now_),
            .under = mister::app::phase::kind(stage()),
            .gen = gen_of(now_)
        };
        const Step step = advance(now_, on, f);
        now_ = step.next;
        ++tally_.taken[step.row];
        if (t.origin == Origin::Tolerance)
            tally_.tolerated.add();
        if (t.origin == Origin::Refusal)
            tally_.misrouted.add();
        return t;
    }

    [[nodiscard]] constexpr bool refuse(Stimulus on) noexcept {
        const std::size_t i = row_index(mister::app::phase::kind(now_), on);
        ++tally_.taken[i];
        tally_.refused.add();
        return kTransitions[i].origin == Origin::Refusal;
    }

    [[nodiscard]] constexpr Stage stage() const noexcept { return stage_of(now_); }

    [[nodiscard]] constexpr bool is(PhaseKind k) const noexcept {
        return mister::app::phase::kind(now_) == k;
    }

    template <class T>
    [[nodiscard]] constexpr const T* in_stage() const noexcept {
        if (const auto* r = std::get_if<Recovering>(&now_))
            return std::get_if<T>(&r->under);
        if (const auto* b = std::get_if<Rebooting>(&now_))
            return std::get_if<T>(&b->under);
        return std::get_if<T>(&now_);
    }

    [[nodiscard]] constexpr std::optional<os::Deadline> bound() const noexcept {
        return bound_of(stage());
    }

    constexpr void rebound(const os::Deadline& due) noexcept {
        Stage s = stage();
        if (bound_of(s))
            s = with_bound(s, due);
        put_stage_(s);
    }

    constexpr void end_bound() noexcept {
        Stage s = stage();
        s = with_bound(s, std::nullopt);
        put_stage_(s);
    }

    [[nodiscard]] constexpr bool spend_identity_try(std::uint32_t budget) noexcept {
        Stage s = stage();
        bool spent = false;
        if (auto* a = std::get_if<AwaitIdentity>(&s))
            spent = budget != 0 && ++a->tries > budget;
        put_stage_(s);
        return spent;
    }

    [[nodiscard]] constexpr bool front_end_owed() const noexcept {
        const Refused* r = in_stage<Refused>();
        return r != nullptr && r->front_end;
    }

    constexpr void drop_front_end() noexcept {
        Stage s = stage();
        if (auto* r = std::get_if<Refused>(&s))
            r->front_end = false;
        put_stage_(s);
    }

    constexpr void wedge() noexcept {
        Stage s = stage();
        if (const auto* w = std::get_if<AwaitConfStr>(&s); w != nullptr && w->loaded)
            s = Idle{};
        put_stage_(s);
    }

    [[nodiscard]] constexpr std::uint32_t cores_made() const noexcept {
        std::uint32_t n = 0;
        for (std::size_t i = 0; i < kTransitions.size(); ++i)
            if (kTransitions[i].on == Stimulus::CoreMade)
                n += tally_.taken[i];
        return n;
    }

private:
    Arm now_{};
    Tally tally_{};

    constexpr void put_stage_(const Stage& s) noexcept {
        if (mister::app::phase::kind(now_) >= PhaseKind::Recovering) {
            now_ = with_under(now_, s);
        } else {
            now_ = arm_of_stage(s);
        }
    }
};

static_assert(
    !std::is_aggregate_v<SwitchPhase>,
    "SwitchPhase builds from Arm; its arm and tally are private to the table"
);

[[nodiscard]] consteval bool wedge_rests_only_a_loaded_wait() {
    for (const bool loaded : {false, true}) {
        const Facts f{.gen = proto::BindGeneration{1}, .loaded = loaded};
        for (std::size_t st = 0; st < kStages; ++st) {
            const auto k = static_cast<PhaseKind>(st);
            const PhaseKind rest = k == PhaseKind::AwaitConfStr && loaded ? PhaseKind::Idle : k;
            for (const PhaseKind o : {k, PhaseKind::Recovering, PhaseKind::Rebooting}) {
                SwitchPhase t{o == k ? make(k, f) : over(o, stage_of(make(k, f)), f)};
                t.wedge();
                if (t.kind() != (o == k ? rest : o) || kind(t.stage()) != rest)
                    return false;
            }
        }
    }
    return true;
}

static_assert(wedge_rests_only_a_loaded_wait(), "a wedge moves only a loaded CONF_STR wait");

}
