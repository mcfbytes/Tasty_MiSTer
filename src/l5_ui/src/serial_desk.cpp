// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/serial_desk.h"

#include <optional>

#include "app/uart_mode_facts.h"
#include "ui/core_port.h"
#include "ui/page_ask.h"
#include "ui/page_call.h"
#include "ui/page_context.h"

namespace mister::ui {

infra::OptRef<const app::UartView> SerialDesk::view(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    const std::optional<app::UartView>& live = at.ctx.core.uart();
    if (!live || !live->capable())
        return {};
    return infra::OptRef<const app::UartView>{*live};
}

app::UartPersist SerialDesk::live(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view(at);
    return v ? v->binding.live() : app::UartPersist{};
}

SpeedList SerialDesk::speeds(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view(at);
    return v ? SpeedList{v->menu(app::uart_mode_facts(live(at).mode).space)} : SpeedList{};
}

SpeedList::Pick SerialDesk::pick(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view(at);
    if (!v)
        return SpeedList::Pick{};
    return speeds(at).place_of(v->binding.picks().in(app::uart_mode_facts(live(at).mode).space));
}

bool SerialDesk::enter(app::UartPersist pair, Apply apply, PageCall& at) {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view(at.view());
    return ask_(pair, v ? v->binding.picks() : app::UartBinding::Picks{}, apply, at);
}

bool SerialDesk::latch(cores::BaudRate speed, Apply apply, PageCall& at) {
    TASTY_SEAT_BODY(SerialDesk);
    const infra::OptRef<const app::UartView> v = view(at.view());
    const app::UartPersist pair = live(at.view());
    const app::UartBinding::Picks picks = v ? v->binding.picks() : app::UartBinding::Picks{};
    return ask_(pair, picks.with(app::uart_mode_facts(pair.mode).space, speed), apply, at);
}

void SerialDesk::restart(PageCall& at) {
    TASTY_SEAT_BODY(SerialDesk);
    const app::UartPersist now = live(at.view());
    if (now.mode != app::UartMode::None)
        (void)enter(now, Apply::Restart, at);
}

bool SerialDesk::ask_(
    app::UartPersist pair,
    app::UartBinding::Picks picks,
    Apply apply,
    PageCall& at
) {
    const infra::OptRef<const app::UartView> v = view(at.view());
    const bool landed = v
        && push_ask(at.ctx.ui_requests,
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
