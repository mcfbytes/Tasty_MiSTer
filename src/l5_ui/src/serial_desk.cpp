// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/serial_desk.h"

#include <optional>

#include "app/uart_mode_facts.h"
#include "ui/core_port.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"

namespace mister::ui {

infra::OptRef<const app::UartView> SerialDesk::view() const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    if (!ctx_)
        return {};
    const std::optional<app::UartView>& live = ctx_->core.uart();
    if (!live || !live->capable())
        return {};
    return infra::OptRef<const app::UartView>{*live};
}

app::UartPersist SerialDesk::live() const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view();
    return v ? v->binding.live() : app::UartPersist{};
}

SpeedList SerialDesk::speeds() const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view();
    return v ? SpeedList{v->menu(app::uart_mode_facts(live().mode).space)} : SpeedList{};
}

SpeedList::Pick SerialDesk::pick() const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view();
    if (!v)
        return SpeedList::Pick{};
    return speeds().place_of(v->binding.picks().in(app::uart_mode_facts(live().mode).space));
}

bool SerialDesk::enter(app::UartPersist pair, Apply apply) {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view();
    return ask_(pair, v ? v->binding.picks() : app::UartBinding::Picks{}, apply);
}

bool SerialDesk::latch(cores::BaudRate speed, Apply apply) {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view();
    const app::UartPersist pair = live();
    const app::UartBinding::Picks picks = v ? v->binding.picks() : app::UartBinding::Picks{};
    return ask_(pair, picks.with(app::uart_mode_facts(pair.mode).space, speed), apply);
}

void SerialDesk::restart() {
    TASTY_SEAT_BODY(SerialDesk);
    const app::UartPersist now = live();
    if (now.mode != app::UartMode::None)
        (void)enter(now, Apply::Restart);
}

bool SerialDesk::ask_(app::UartPersist pair, app::UartBinding::Picks picks, Apply apply) {
    const infra::OptRef<const app::UartView> v = view();
    const bool landed = v
        && push_ask(ctx_->ui_requests,
                    app::UiRequest::SetUart{
                        .picks = picks,
                        .pair = pair,
                        .scope = v->scope,
                        .apply = apply
                    });
    if (!landed)
        refuse();
    return landed;
}

}
