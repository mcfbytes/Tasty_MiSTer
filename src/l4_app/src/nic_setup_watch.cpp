// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/nic_setup_watch.h"

#include <array>

#include "infra/message_sum.h"
#include "svc/nic_link.h"
#include "svc/vfs.h"

namespace mister::app {

std::optional<InfoId> NicSetupWatch::look(const Look& now) {
    TASTY_SEAT_BODY(NicSetupWatch);
    if (!inbox_ || !cell_)
        return std::nullopt;
    const cores::NicChoice choice = now.role.choice(now.status);
    const bool same_core = asked_ && asked_->gen == now.gen;
    const bool same_card = same_core && asked_->choice.same_card(choice);
    if (same_card) {

        const bool again = !asked_->ready && choice.on && !asked_->choice.on;
        if (!again) {
            asked_->choice = choice;
            return std::nullopt;
        }
    }
    const cores::NicSetupVerdict verdict = now.role.compose(choice, now.vfs, now.home, setup_);
    if (verdict == cores::NicSetupVerdict::NoCard) {

        if (!inbox_->push(infra::make<svc::NicControl>(svc::NicControl::Stop{})))
            return std::nullopt;
        asked_ = Asked{.gen = now.gen, .choice = choice, .ready = false};
        return std::nullopt;
    }
    const bool ready = verdict == cores::NicSetupVerdict::Ready;
    if (ready)
        cell_->publish(setup_);
    svc::NicLink link = svc::NicLink::Off;
    if (ready && choice.fitted)
        link = setup_.is_tap() ? svc::NicLink::Tap : svc::NicLink::Eth0;

    const std::array asks{
        infra::make<svc::NicControl>(svc::NicControl::Stop{}),
        infra::make<svc::NicControl>(svc::NicControl::Start{
            .make = now.make,
            .link = link,
            .picked = choice.on,
            .window = now.role.window()
        })
    };
    if (!inbox_->push_all(asks))
        return std::nullopt;
    asked_ = Asked{.gen = now.gen, .choice = choice, .ready = ready};
    if (!choice.on)
        return std::nullopt;
    if (verdict == cores::NicSetupVerdict::NoRom)
        return InfoId::NicRomMissing;
    if (verdict == cores::NicSetupVerdict::BadRom)
        return InfoId::NicRomBad;

    if (same_core && !same_card && now.role.applies_on_reset())
        return InfoId::NicChanged;
    return std::nullopt;
}

}
