// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>
#include <utility>

#include "app/link_event_facts.h"
#include "infra/message_sum.h"
#include "proto/link_event.h"

namespace mister::app {

template <EventSink Seat>
struct LinkEventRoutes {
    template <class A>
    static constexpr bool routed = routed_to<A>(Seat);
};

template <class S>
concept LinkEventMainSink = requires(S& s, const proto::LinkEvent& m) {
    s.on(std::declval<const proto::LinkEvent::ReadyEdge&>());
    s.on(std::declval<const proto::LinkEvent::BlockRequest&>());
    s.on(std::declval<const proto::LinkEvent::IdentityMatched&>());
    s.on(std::declval<const proto::LinkEvent::IdentityMismatch&>());
    s.on(std::declval<const proto::LinkEvent::ConfStr&>());
    s.on(std::declval<const proto::LinkEvent::SaveBytes&>());
    s.on(std::declval<const proto::LinkEvent::CoreMade&>());
    s.on(std::declval<const proto::LinkEvent::StartRefused&>());
    s.on(std::declval<const proto::LinkEvent::RebootQuiesced&>());
    s.on(std::declval<const proto::LinkEvent::PolledWord&>());
    s.misrouted(m);
};

template <class S>
concept LinkEventUiSink = requires(S& s, const proto::LinkEvent& m) {
    s.on(std::declval<const proto::LinkEvent::ButtonLevel&>());
    s.on(std::declval<const proto::LinkEvent::OsdMask&>());
    s.on(std::declval<const proto::LinkEvent::PolledWord&>());
    s.on(std::declval<const proto::LinkEvent::FrameReply&>());
    s.misrouted(m);
};

struct LinkEventMenuRoutes {
    template <class A>
    static constexpr bool routed = std::is_same_v<A, proto::LinkEvent::ButtonLevel>
        || std::is_same_v<A, proto::LinkEvent::OsdMask>
        || std::is_same_v<A, proto::LinkEvent::PolledWord>;
};

template <class S>
concept LinkEventMenuSink = requires(S& s, const proto::LinkEvent& m) {
    s.on(std::declval<const proto::LinkEvent::ButtonLevel&>());
    s.on(std::declval<const proto::LinkEvent::OsdMask&>());
    s.on(std::declval<const proto::LinkEvent::PolledWord&>());
    s.misrouted(m);
};

template <class S>
concept LinkEventInputSink = requires(S& s, const proto::LinkEvent& m) {
    s.on(std::declval<const proto::LinkEvent::Ps2Control&>());
    s.on(std::declval<const proto::LinkEvent::Ps2ControlEnded&>());
    s.on(std::declval<const proto::LinkEvent::KeyboardLeds&>());
    s.on(std::declval<const proto::LinkEvent::PolledFrame&>());
    s.on(std::declval<const proto::LinkEvent::PolledWord&>());
    s.misrouted(m);
};

struct LinkEventSinkOf {
    using Result = EventSink;

    template <class A>
    EventSink on(const A&) const noexcept {
        return kLinkEventFacts[infra::ordinal(A::kKind)].sink;
    }

    EventSink on(const proto::LinkEvent::PolledWord& w) const noexcept {
        return poll_sink(w.shape);
    }

    EventSink misrouted(const proto::LinkEvent&) const noexcept { return EventSink::kCount; }
};

[[nodiscard]] inline EventSink sink_for(const proto::LinkEvent& e) noexcept {
    LinkEventSinkOf of{};
    return infra::dispatch<infra::AllRouted>(e, of);
}

}
