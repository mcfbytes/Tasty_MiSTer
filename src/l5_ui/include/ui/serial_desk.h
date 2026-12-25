// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/uart_binding.h"
#include "app/uart_persist.h"
#include "app/uart_view.h"
#include "app/ui_request.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/speed_list.h"

namespace mister::ui {

struct PageContext;

class SerialDesk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Apply = app::UiRequest::UartApply;

    SerialDesk() = default;
    SerialDesk(const SerialDesk&) = delete;
    SerialDesk& operator=(const SerialDesk&) = delete;

    void bind(PageContext& ctx) noexcept { ctx_ = infra::OptRef<PageContext>{ctx}; }

    [[nodiscard]] infra::OptRef<const app::UartView> view() const noexcept;

    [[nodiscard]] app::UartPersist live() const noexcept;

    [[nodiscard]] SpeedList speeds() const noexcept;
    [[nodiscard]] SpeedList::Pick pick() const noexcept;

    bool enter(app::UartPersist pair, Apply apply);

    bool latch(cores::BaudRate speed, Apply apply);

    void restart();

    void refuse() noexcept { refusals_.add(); }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    bool ask_(app::UartPersist pair, app::UartBinding::Picks picks, Apply apply);

    infra::OptRef<PageContext> ctx_{};
    infra::Tally refusals_{};
};

}
