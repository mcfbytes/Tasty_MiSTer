// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <span>

#include "app/config_value_cell.h"
#include "app/load_choice_ask.h"
#include "app/save_state_facts.h"
#include "app/slot_occupancy.h"
#include "app/types.h"
#include "app/uart_view.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::ui {

class CorePort {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        infra::OptRef<const app::SlotOccupancyCell> occupancy{};
        infra::OptRef<const app::LoadChoiceCell> choice{};
        infra::OptRef<const app::UartViewCell> uart{};
        infra::OptRef<const app::SaveStateFactsCell> save_states{};
        infra::OptRef<const app::ConfigValueCell> config_value{};
    };

    explicit CorePort(Wiring wiring) noexcept;
    CorePort(const CorePort&) = delete;
    CorePort& operator=(const CorePort&) = delete;

    bool pump() noexcept;

    [[nodiscard]] bool pending() const noexcept;

    [[nodiscard]] std::optional<app::SlotHolding> holding(
        proto::FileRowId row,
        proto::BindGeneration drawn
    ) const noexcept;

    [[nodiscard]] const app::SlotOccupancy* occupancy() const noexcept { return occupancy_.get(); }

    [[nodiscard]] proto::BindGeneration conf_gen() const noexcept {
        return occupancy_ ? occupancy_->conf_gen : proto::BindGeneration{};
    }

    [[nodiscard]] bool choice_unopened() const noexcept;

    [[nodiscard]] const app::LoadChoiceAsk* choice() const noexcept { return choice_.get(); }

    void opened(proto::CorrelationTag asked) noexcept { opened_ = asked; }

    [[nodiscard]] const std::optional<app::UartView>& uart() const noexcept { return uart_; }

    [[nodiscard]] bool savestate_live() const noexcept;

    [[nodiscard]] std::span<const std::byte> config_value() const noexcept;

private:
    Wiring wiring_;
    app::SlotOccupancyCell::Reader occupancy_reader_{};
    app::LoadChoiceCell::Reader choice_reader_{};
    app::UartViewCell::Reader uart_reader_{};
    app::SaveStateFactsCell::Reader states_reader_{};
    app::ConfigValueCell::Reader config_reader_{};

    std::unique_ptr<app::SlotOccupancy> occupancy_{};
    std::unique_ptr<app::SlotOccupancy> occupancy_scratch_{};
    std::unique_ptr<app::LoadChoiceAsk> choice_{};
    std::unique_ptr<app::LoadChoiceAsk> choice_scratch_{};
    std::unique_ptr<app::ConfigValueImage> config_{};
    std::unique_ptr<app::ConfigValueImage> config_scratch_{};
    std::optional<app::UartView> uart_{};
    std::optional<app::SaveStateFacts> states_{};
    proto::CorrelationTag opened_{};
};

}
