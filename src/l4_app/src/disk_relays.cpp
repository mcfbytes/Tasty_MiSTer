// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/disk_relays.h"

#include <optional>

#include "infra/prelude.h"

namespace mister::app {

void DiskRelays::pump_on_caller() noexcept {

    if (sealed_) {
        sealed_pumps_.add();
        return;
    }
    const SeatScope stands_in_for_io{SeatTag::Io};
    serve();
}

cores::DiskPorts DiskRelays::ports() noexcept {
    cores::DiskPorts ports{};
    for (DiskRelay& relay : relays_)
        ports[relay.protocol()] = infra::OptRef<cores::IDiskPort>{relay};
    return ports;
}

DiskAttachSeq DiskRelays::attach(const cores::DiskServantSet& servants) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelays, A);
    order_ = order_.next();
    proto::DiskProtocolSet dealt{};
    for (DiskRelay& relay : relays_) {
        const infra::OptRef<cores::IDiskServant> servant = infra::opt_ref_of(
            servants[relay.protocol()].get()
        );
        if (servant)
            dealt = dealt.with(relay.protocol());
        relay.attach(order_, servant);
    }
    deal_(dealt);
    return order_;
}

DiskAttachSeq DiskRelays::detach() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelays, A);
    order_ = order_.next();
    for (DiskRelay& relay : relays_)
        relay.attach(order_, {});
    deal_(proto::DiskProtocolSet{});
    return order_;
}

bool DiskRelays::settle_attach(DiskAttachSeq order) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelays, A);
    bool home = true;
    for (DiskRelay& relay : relays_)
        home = relay.settle_attach(order) && home;
    return home;
}

proto::FioWordCount DiskRelays::take_round_words() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelays, A);
    proto::FioWordCount wrote{};
    for (DiskRelay& relay : relays_)
        wrote += relay.take_round_words();
    pass_token_();
    return wrote;
}

void DiskRelays::deal_(proto::DiskProtocolSet dealt) noexcept {
    dealt_ = dealt;
    holder_ = proto::DiskProtocol::None;
    for (DiskRelay& relay : relays_) {
        relay.yield_token();
        if (holder_ != proto::DiskProtocol::None || !dealt.contains(relay.protocol()))
            continue;
        holder_ = relay.protocol();
        relay.hold_token();
    }
}

void DiskRelays::pass_token_() noexcept {
    const infra::OptRef<DiskRelay> holder = relay(holder_);
    if (!holder || !holder->token_spent())
        return;
    holder->yield_token();
    holder_ = next_holder_();
    if (const infra::OptRef<DiskRelay> next = relay(holder_))
        next->hold_token();
}

proto::DiskProtocol DiskRelays::next_holder_() const noexcept {
    bool past = false;
    std::optional<proto::DiskProtocol> first{};
    for (const DiskRelay& relay : relays_) {
        const proto::DiskProtocol p = relay.protocol();
        if (dealt_.contains(p)) {
            if (past)
                return p;
            if (!first)
                first = p;
        }
        if (p == holder_)
            past = true;
    }
    return first.value_or(holder_);
}

void DiskRelays::serve() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelays, B);
    for (DiskRelay& relay : relays_)
        relay.serve();
}

bool DiskRelays::idle() const noexcept {
    for (const DiskRelay& relay : relays_)
        if (!relay.idle())
            return false;
    return true;
}

infra::OptRef<DiskRelay> DiskRelays::relay(proto::DiskProtocol protocol) noexcept {
    for (DiskRelay& relay : relays_)
        if (relay.protocol() == protocol)
            return infra::OptRef<DiskRelay>{relay};
    return {};
}

}
