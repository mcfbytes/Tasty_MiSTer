// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/engine_types.h"
#include "svc/input/held_keys.h"
#include "svc/input/packed_keys.h"
#include "svc/types.h"

namespace mister::svc::input {

struct ButtonMap;
class MapStore;
struct DeviceIdentity;
struct DeviceReport;

inline constexpr std::size_t kAdvancedCodes = 4;
using AdvancedCodes = std::array<EvdevCode, kAdvancedCodes>;

struct AdvancedRule {
    JoyMask buttons{};
    AdvancedCodes outputs{};
    AdvancedCodes inputs{};
    AutofireRateIndex autofire{};

    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] bool live() const noexcept { return !inputs.front().is_unset(); }

    [[nodiscard]] bool acts() const noexcept {
        return live() && !(outputs.front().is_unset() && buttons.empty());
    }

    friend constexpr bool operator==(const AdvancedRule&, const AdvancedRule&) = default;
};

struct AdvancedMap {
    TASTY_SEAT_EXEMPT(component);
    std::array<AdvancedRule, AdvancedSlot::kCount> rules{};

    [[nodiscard]] const AdvancedRule& at(AdvancedSlot slot) const noexcept {
        return infra::at_index(rules, slot);
    }

    [[nodiscard]] AdvancedRule& at(AdvancedSlot slot) noexcept {
        return infra::at_index(rules, slot);
    }

    [[nodiscard]] std::optional<AdvancedSlot> first_free() const noexcept;

    [[nodiscard]] std::optional<AdvancedSlot> put(const AdvancedRule& rule) noexcept;

    [[nodiscard]] bool store(std::optional<AdvancedSlot> from, const AdvancedRule& rule) noexcept;

    void erase(AdvancedSlot slot) noexcept;

    [[nodiscard]] static Ex<AdvancedMap> decode(const ButtonMap& map);
    [[nodiscard]] ButtonMap encode() const;

    [[nodiscard]] static Ex<AdvancedMap> from_jk(const ButtonMap& jk);
    friend constexpr bool operator==(const AdvancedMap&, const AdvancedMap&) = default;
};

[[nodiscard]] std::optional<AdvancedMap> load_advanced_map(
    const MapStore& maps,
    std::string_view core,
    const DeviceIdentity& id,
    bool mod
);

class AdvancedState {
    TASTY_SEAT_EXEMPT(component);

public:
    void bind(std::optional<AdvancedMap> map) noexcept;

    void bind(std::optional<AdvancedMap> map, std::span<const PackedKeys> wire) noexcept;

    [[nodiscard]] bool bound() const noexcept { return map_.has_value(); }

    void evaluate(const HeldKeys& down, DeviceReport& report) noexcept;

    void rebase(JoyMask reported) noexcept { published_ = reported; }

private:
    using WithheldInputs = std::bitset<kAdvancedCodes>;

    struct RuleOut {
        JoyMask adds{};
        WithheldInputs withheld{};
    };

    [[nodiscard]] WithheldInputs make_(const AdvancedRule& rule, DeviceReport& report) noexcept;
    void break_(
        const AdvancedRule& rule,
        WithheldInputs withheld,
        const HeldKeys& down,
        DeviceReport& report
    ) noexcept;
    void flush_due_(const HeldKeys& down, DeviceReport& report) noexcept;
    [[nodiscard]] JoyMask buttons_of_(EvdevCode code) const noexcept;
    [[nodiscard]] bool is_key_class_(EvdevCode code) const noexcept;

    std::optional<AdvancedMap> map_{};
    std::optional<WireWords> wire_{};
    std::array<RuleOut, AdvancedSlot::kCount> outs_{};

    std::bitset<AdvancedSlot::kCount> held_rules_{};
    JoyMask published_{};

    HeldKeys release_due_{};
    HeldKeys repress_due_{};
};

}
