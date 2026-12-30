// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/ring_ether_card.h"

#include <cstddef>
#include <optional>
#include <span>

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

RingEtherCard::RingEtherCard(const svc::NicGrant& grant) noexcept
    : window_(grant.window),
      port_(grant.port),
      link_(grant.link),
      setup_(grant.setup),
      clock_(grant.clock) {}

svc::NicLinkPlan RingEtherCard::plan_() const noexcept {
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

Ex<void> RingEtherCard::start() {
    TASTY_SEAT_BODY(RingEtherCard);
    try_open_(clock_.now());
    return {};
}

void RingEtherCard::try_open_(Instant now) noexcept {
    tried_ = now;
    const svc::NicLinkPlan plan = plan_();
    if (!port_.open(plan).has_value())
        return;

    port_.prepare(plan, std::nullopt);
    window_.store_slot(RingEtherWindow::kStation, RingEtherWindow::station(port_.host_mac()));
    up_ = true;
}

void RingEtherCard::reset() noexcept {
    TASTY_SEAT_BODY(RingEtherCard);
}

svc::NicPoll RingEtherCard::poll() noexcept {
    TASTY_SEAT_BODY(RingEtherCard);
    svc::NicPoll pass{};
    if (!up_) {
        if (const Instant now = clock_.now(); now - tried_ >= kOpenEvery)
            try_open_(now);
        return pass;
    }
    if (!joined_(pass))
        return pass;
    transmit_(pass);
    receive_(pass);
    return pass;
}

bool RingEtherCard::joined_(svc::NicPoll& pass) noexcept {
    const RingEtherMagic magic{window_.load_slot(RingEtherWindow::kMagic)};
    if (!magic.alive())
        return false;
    if (epoch_ != magic.epoch()) {
        if (epoch_)
            pass.restarts.add();
        epoch_ = magic.epoch();
        tx_read_ = {};
        rx_written_ = {};
    }
    return true;
}

void RingEtherCard::transmit_(svc::NicPoll& pass) noexcept {
    const auto written = RingEtherCount::of(window_.load_slot(RingEtherWindow::kTxWritten));

    if (written.overruns(tx_read_)) {
        tx_read_ = written;
        pass.overruns.add();
    }
    for (; tx_read_ != written; ++tx_read_) {
        const infra::ByteOffset slot = RingEtherWindow::slot(RingEtherWindow::kTx, tx_read_);
        const infra::ByteCount length = RingEtherWindow::length(window_.load_slot(slot));
        pass.commands.add();
        if (!RingEtherWindow::carries(length))
            continue;
        frame_.received(length);
        window_.copy_out(slot + RingEtherWindow::kPayload, frame_.data());
        port_.send(frame_.view());
        pass.frames_out.add();
    }
    window_.store_slot(RingEtherWindow::kTxRead, tx_read_.word());
}

void RingEtherCard::receive_(svc::NicPoll& pass) noexcept {
    const auto taken = RingEtherCount::of(window_.load_slot(RingEtherWindow::kRxRead));

    if (rx_written_.overruns(taken)) {
        rx_written_ = taken;
        pass.overruns.add();
    }
    for (int turn = 0; turn < kReceiveTurns && !rx_written_.fills(taken); ++turn) {
        const std::span<const std::byte> got = port_.receive(frame_.receive_area());
        if (got.empty())
            return;
        const infra::ByteCount length{got.size()};
        if (!RingEtherWindow::carries(length))
            continue;
        const infra::ByteOffset slot = RingEtherWindow::slot(RingEtherWindow::kRx, rx_written_);

        window_.copy_in(slot + RingEtherWindow::kPayload, got);
        window_.store_slot(slot, RingEtherWindow::length_word(length));
        ++rx_written_;
        window_.store_slot(RingEtherWindow::kRxWritten, rx_written_.word());
        pass.frames_in.add();
    }
}

void RingEtherCard::stop() noexcept {
    TASTY_SEAT_BODY(RingEtherCard);
    port_.close();
    up_ = false;
}

void RingEtherCard::rest() noexcept {
    TASTY_SEAT_BODY(RingEtherCard);
}

std::unique_ptr<svc::INicPersonality> make_ring_ether_card(const svc::NicGrant& grant) {
    return std::make_unique<RingEtherCard>(grant);
}

}
