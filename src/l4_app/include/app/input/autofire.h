// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "app/core_frame_record.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "proto/pad_masks.h"
#include "svc/input/autofire_rules.h"
#include "svc/input/engine_types.h"
#include "svc/input_gates.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputDevice;
}

namespace mister::app::input {

struct RatedButtons {
    svc::JoyMask bits{};
    svc::input::AutofireRateIndex rate{};
    svc::input::AutofireFrame since{};

    [[nodiscard]] constexpr bool listed() const noexcept { return !bits.empty(); }

    friend constexpr bool operator==(const RatedButtons&, const RatedButtons&) = default;
};

struct HeldFireSince {
    svc::input::HeldFire fire{};
    svc::input::AutofireFrame since{};

    [[nodiscard]] constexpr bool listed() const noexcept { return !fire.bits.empty(); }

    friend constexpr bool operator==(const HeldFireSince&, const HeldFireSince&) = default;
};

template <class Row, std::size_t N>
[[nodiscard]] constexpr std::span<const Row> listed_slots(
    const std::array<Row, N>& table
) noexcept {
    return {table.begin(), std::ranges::find_if_not(table, &Row::listed)};
}

struct PlayerHand {
    std::uint8_t v = 0;
    friend constexpr bool operator==(PlayerHand, PlayerHand) = default;
};

inline constexpr PlayerHand kPadHand{0};
inline constexpr PlayerHand kDialHand{1};

struct HandAutofire {
    TASTY_SEAT_RESIDENT(Input);
    static constexpr std::size_t kRows = 32;
    std::array<RatedButtons, kRows> rows{};
    std::array<HeldFireSince, svc::AdvancedSlot::kCount> fires{};
    svc::JoyMask seen{};

    [[nodiscard]] std::span<const RatedButtons> rated() const noexcept {
        return listed_slots(rows);
    }

    [[nodiscard]] std::span<RatedButtons> rated() noexcept {
        return std::span<RatedButtons>{rows}.first(std::as_const(*this).rated().size());
    }

    [[nodiscard]] std::span<const HeldFireSince> held() const noexcept {
        return listed_slots(fires);
    }
};

struct PlayerAutofire {
    TASTY_SEAT_RESIDENT(Input);
    infra::IndexedArray<HandAutofire, 2, PlayerHand> hands{};
    svc::JoyMask last{};
    PlayerHand last_hand{};
    svc::input::AutofireFrame last_since{};
    bool toggle_taken = false;
};

class Autofire {
    TASTY_SEAT_RESIDENT(Input);

public:
    Autofire(const os::IClock& clock, infra::OptRef<const CoreFrameCell> frames) noexcept;
    Autofire(const Autofire&) = delete;
    Autofire& operator=(const Autofire&) = delete;

    void set_rules(svc::input::AutofireRules rules) noexcept;

    [[nodiscard]] bool on_report(
        const svc::input::InputDevice& d,
        std::optional<svc::PlayerIndex> player,
        svc::InputGates gates
    ) noexcept;

    void on_gone(const svc::input::InputDevice& d, std::optional<svc::PlayerIndex> player) noexcept;

    void tick() noexcept;

    [[nodiscard]] bool owes_publish() const noexcept { return owed_; }

    [[nodiscard]] proto::PadMasks split(svc::PlayerIndex player, svc::JoyMask held) const noexcept;

    [[nodiscard]] infra::ParkTimeout bound() const noexcept;

    void reset() noexcept;
    [[nodiscard]] std::optional<svc::input::InputNotice> take_notice() noexcept;

private:
    struct Phase {
        svc::JoyMask rated{};
        svc::JoyMask pressed{};
    };

    [[nodiscard]] static PlayerHand hand_of_(const svc::input::InputDevice& d) noexcept;
    [[nodiscard]] Phase phase_(const HandAutofire& h, svc::input::AutofireFrame at) const noexcept;
    [[nodiscard]] bool pulse_moved_(svc::input::AutofireFrame before) const noexcept;
    [[nodiscard]] bool pulsing_() const noexcept;
    void take_core_(const CoreFrameRecord& r) noexcept;
    void note_fires_(HandAutofire& h, const svc::input::HeldFires& fires) const noexcept;
    void note_presses_(HandAutofire& h, svc::JoyMask pressed) const noexcept;
    [[nodiscard]] bool step_(PlayerAutofire& p, svc::InputGates gates) noexcept;
    [[nodiscard]] svc::input::AutofireRateIndex step_row_(
        HandAutofire& h,
        svc::JoyMask bits,
        svc::input::AutofireFrame since
    ) const noexcept;
    [[nodiscard]] svc::input::InputNotice notice_of_(
        svc::JoyMask bits,
        svc::input::AutofireRateIndex rate
    ) const noexcept;
    [[nodiscard]] static svc::input::AutofireFrame frame_on_clock_(
        os::RawMonotonicClock::time_point at
    ) noexcept;

    const os::IClock& clock_;
    infra::OptRef<const CoreFrameCell> frames_;
    CoreFrameCell::Reader frames_reader_{};
    CoreFrameRecord frame_scratch_{};
    svc::input::AutofireRules rules_{};
    infra::IndexedArray<PlayerAutofire, svc::kMaxPlayers, svc::PlayerIndex> players_{};
    svc::input::AutofireFrame frame_{};
    svc::input::AutofireFrame clock_mark_{};
    svc::input::AutofireFrame core_mark_{};
    CoreFrameEpoch core_epoch_{};
    bool core_paced_ = false;
    bool owed_ = false;
    std::optional<svc::input::InputNotice> notice_{};
};

}
