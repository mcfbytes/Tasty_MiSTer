// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/input/device_roster.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/input/advanced_map.h"
#include "svc/types.h"
#include "app/map_sources.h"
#include "ui/types.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::svc {
class ConfigSnapshot;
}

namespace mister::ui {

class AdvancedDoc final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Recording {
        std::span<const svc::EvdevCode> chord;
        std::span<const svc::EvdevCode> keys;
    };

    [[nodiscard]] static bool side_full(std::span<const svc::EvdevCode> codes) noexcept;

    [[nodiscard]] static AdvancedDoc load(
        const app::input::RosterEntry& device,
        std::string_view core,
        const app::MapSources& from,
        infra::OptRef<const svc::ConfigSnapshot> rates = {}
    );

    [[nodiscard]] static bool forget(
        const app::input::RosterEntry& device,
        std::string_view core,
        app::recents::UiWriteLane& writes
    );

    [[nodiscard]] static std::optional<svc::JoyMask> button_mask(RowIndex index) noexcept;

    AdvancedDoc(AdvancedDoc&&) noexcept;
    AdvancedDoc& operator=(AdvancedDoc&&) = delete;
    ~AdvancedDoc();

    [[nodiscard]] bool used(svc::AdvancedSlot slot) const noexcept;
    [[nodiscard]] std::size_t count() const noexcept;

    [[nodiscard]] std::optional<svc::AdvancedSlot> first_free() const noexcept;
    [[nodiscard]] std::vector<svc::EvdevCode> inputs(svc::AdvancedSlot slot) const;
    [[nodiscard]] std::vector<svc::EvdevCode> outputs(svc::AdvancedSlot slot) const;
    [[nodiscard]] svc::JoyMask buttons(svc::AdvancedSlot slot) const noexcept;

    [[nodiscard]] std::string rate_label(svc::AdvancedSlot slot) const;

    void next_rate(svc::AdvancedSlot slot) noexcept;
    void prev_rate(svc::AdvancedSlot slot) noexcept;

    [[nodiscard]] svc::input::AdvancedRule rule(svc::AdvancedSlot slot) const noexcept;

    [[nodiscard]] bool store(
        std::optional<svc::AdvancedSlot> from,
        const svc::input::AdvancedRule& rule
    ) noexcept;

    [[nodiscard]] std::string label_of(svc::input::AutofireRateIndex rate) const;
    [[nodiscard]] svc::input::AutofireRateIndex rate_after(
        svc::input::AutofireRateIndex rate
    ) const noexcept;
    [[nodiscard]] svc::input::AutofireRateIndex rate_before(
        svc::input::AutofireRateIndex rate
    ) const noexcept;

    std::optional<svc::AdvancedSlot> record(svc::AdvancedSlot slot, Recording recorded);
    void set_buttons(svc::AdvancedSlot slot, svc::JoyMask buttons) noexcept;

    void erase(svc::AdvancedSlot slot) noexcept;
    [[nodiscard]] bool save(app::recents::UiWriteLane& writes) const;

private:
    struct Impl;
    explicit AdvancedDoc(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

}
