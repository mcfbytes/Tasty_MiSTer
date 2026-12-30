// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/sonic_card.h"

#include <algorithm>
#include <expected>
#include <string_view>

#include "cores/mac/lc_ether_front.h"
#include "cores/mac/quadra_ether_front.h"
#include "infra/prelude.h"

namespace mister::cores::mac {

template <SonicFront Front>
std::span<const std::byte> SonicCard<Front>::Held::view() const noexcept {
    return std::span<const std::byte>(bytes).first(size.size());
}

template <SonicFront Front>
SonicCard<Front>::SonicCard(const svc::NicGrant& grant) noexcept
    : window_(grant.window),
      port_(grant.port),
      link_(grant.link),
      setup_(grant.setup),
      clock_(grant.clock),
      front_(window_, port_, clock_),
      chip_(front_.bus(), Front::kAcknowledge) {}

template <SonicFront Front>
svc::NicLinkPlan SonicCard<Front>::plan_() const noexcept {
    const std::string_view iface = setup_.iface.view();
    return svc::NicLinkPlan{
        .link = link_,
        .iface = iface,
        .parent = iface,
        .delivery = setup_.is_tap() ? svc::NicLinkPlan::Delivery::Tap
                                    : svc::NicLinkPlan::Delivery::Shared,
        .under_too = true
    };
}

template <SonicFront Front>
Ex<void> SonicCard<Front>::start() {
    TASTY_SEAT_BODY(SonicCard);
    if (!Front::complete(setup_))
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    Front::hide(window_);
    try_open_(clock_.now());
    return {};
}

template <SonicFront Front>
void SonicCard<Front>::try_open_(Instant now) noexcept {
    tried_ = now;
    const svc::NicLinkPlan plan = plan_();
    if (!port_.open(plan).has_value())
        return;

    port_.prepare(plan, std::nullopt);
    bring_up_();
}

template <SonicFront Front>
void SonicCard<Front>::bring_up_() noexcept {
    station_ = Front::station(setup_, port_);
    chip_.power_on(setup_.addresses);
    front_.ring().restart();
    front_.restart(setup_);
    held_.clear();
    ticked_.reset();
    front_.stage(setup_, station_);
    front_.publish(chip_);
    front_.show();
    up_ = true;
}

template <SonicFront Front>
void SonicCard<Front>::reset() noexcept {
    TASTY_SEAT_BODY(SonicCard);
    if (!up_)
        return;
    chip_.reset();
    front_.publish(chip_);
}

template <SonicFront Front>
svc::NicPoll SonicCard<Front>::poll() noexcept {
    TASTY_SEAT_BODY(SonicCard);
    svc::NicPoll pass{};
    const Instant now = clock_.now();
    if (!up_) {
        if (now - tried_ >= kOpenEvery)
            try_open_(now);
        return pass;
    }
    front_.begin_pass();
    drain_(pass);
    chip_.continue_transmit();
    for (int turn = 0; turn < kTransmitTurns && chip_.transmitting(); ++turn) {
        drain_(pass);
        chip_.continue_transmit();
    }
    advance_(clock_.now());
    flush_held_(clock_.now(), pass);
    receive_(pass);
    front_.publish(chip_);
    front_.ring().take_counts(pass);
    pass.frames_out.add(front_.take_sent());
    return pass;
}

template <SonicFront Front>
void SonicCard<Front>::drain_(svc::NicPoll& pass) noexcept {
    front_.ring().slurp();
    for (std::size_t n = 0; n < kDrainMax; ++n) {
        const std::optional<SonicRing::Taken> taken = front_.ring().next();
        if (!taken)
            return;
        const SonicCommand& command = taken->command;
        if (!command.valid()) {
            front_.ring().applied(taken->after);
            continue;
        }
        switch (command.kind()) {
            case SonicCommand::Kind::RegisterWrite:
                chip_.write(command.reg(), front_.heard(chip_, command));
                break;
            case SonicCommand::Kind::Reset:
                chip_.reset();
                front_.machine_reset();
                break;
        }
        front_.ring().applied(taken->after);
        pass.commands.add();
        front_.publish(chip_);
    }
}

template <SonicFront Front>
void SonicCard<Front>::advance_(Instant now) noexcept {
    if (ticked_)
        chip_.tick(std::chrono::duration_cast<std::chrono::microseconds>(now - *ticked_));
    ticked_ = now;
}

template <SonicFront Front>
SonicChip::Receipt SonicCard<Front>::offer_(
    std::span<const std::byte> frame,
    svc::NicPoll& pass
) noexcept {
    const SonicChip::Receipt got = chip_.receive(frame);
    if (got == SonicChip::Receipt::Taken)
        pass.frames_in.add();
    return got;
}

template <SonicFront Front>
void SonicCard<Front>::flush_held_(Instant now, svc::NicPoll& pass) noexcept {
    while (!held_.empty()) {
        const Held& next = held_.front();
        if (now - next.at <= kHeldAge && offer_(next.view(), pass) == SonicChip::Receipt::NoRoom)
            return;
        (void)held_.pop();
    }
}

template <SonicFront Front>
void SonicCard<Front>::hold_(std::span<const std::byte> frame, Instant now) noexcept {
    if (frame.size() > kHeldBytes || held_.full())
        return;
    Held h{};
    std::ranges::copy(frame, h.bytes.begin());
    h.size = infra::ByteCount{frame.size()};
    h.at = now;
    (void)held_.push(h);
}

template <SonicFront Front>
void SonicCard<Front>::receive_(svc::NicPoll& pass) noexcept {
    const Instant began = clock_.now();
    while (clock_.now() - began < kReceiveBudget) {
        const std::span<const std::byte> got = port_.receive(frame_.receive_area());
        if (got.empty())
            return;
        const bool ours = got.size() >= svc::MacAddress::kBytes
            && station_.matches(got)
            && !station_.is_group();
        if (ours && !held_.empty()) {
            hold_(got, clock_.now());
            continue;
        }
        if (offer_(got, pass) == SonicChip::Receipt::NoRoom && ours)
            hold_(got, clock_.now());
    }
}

template <SonicFront Front>
void SonicCard<Front>::stop() noexcept {
    TASTY_SEAT_BODY(SonicCard);
    rest();
    port_.close();
    held_.clear();
    up_ = false;
}

template <SonicFront Front>
void SonicCard<Front>::rest() noexcept {
    TASTY_SEAT_BODY(SonicCard);
    Front::hide(window_);
}

template class SonicCard<LcEtherFront>;
template class SonicCard<QuadraEtherFront>;

}
