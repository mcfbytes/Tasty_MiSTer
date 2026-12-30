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
struct PageCall;
struct PageView;

class SerialDesk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Apply = app::UiRequest::UartApply;

    SerialDesk() = default;
    SerialDesk(const SerialDesk&) = delete;
    SerialDesk& operator=(const SerialDesk&) = delete;

    [[nodiscard]] infra::OptRef<const app::UartView> view(const PageView& at) const noexcept;

    [[nodiscard]] app::UartPersist live(const PageView& at) const noexcept;

    [[nodiscard]] SpeedList speeds(const PageView& at) const noexcept;
    [[nodiscard]] SpeedList::Pick pick(const PageView& at) const noexcept;

    bool enter(app::UartPersist pair, Apply apply, PageCall& at);

    bool latch(cores::BaudRate speed, Apply apply, PageCall& at);

    void restart(PageCall& at);

    void refuse() noexcept { refusals_.add(); }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    bool ask_(app::UartPersist pair, app::UartBinding::Picks picks, Apply apply, PageCall& at);
    infra::Tally refusals_{};
};

}
