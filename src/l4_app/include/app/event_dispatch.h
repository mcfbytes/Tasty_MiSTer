// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>
#include <utility>

#include "app/event.h"
#include "infra/message_sum.h"

namespace mister::app {

template <class S>
concept EventUiSink = requires(S& s, const Event& m, const Event::Head& h) {
    s.on(std::declval<const Event::CoreLoaded&>(), h);
    s.on(std::declval<const Event::SessionFailed&>(), h);
    s.on(std::declval<const Event::SdActivity&>(), h);
    s.on(std::declval<const Event::InfoRequest&>(), h);
    s.on(std::declval<const Event::ProgressUpdate&>(), h);
    s.on(std::declval<const Event::RequestRefused&>(), h);
    s.on(std::declval<const Event::ConfStrOnlySession&>(), h);
    s.on(std::declval<const Event::SessionAdvisory&>(), h);
    s.on(std::declval<const Event::SessionEnded&>(), h);
    s.on(std::declval<const Event::RamImageDeclined&>(), h);
    s.on(std::declval<const Event::RequestDone&>(), h);
    s.on(std::declval<const Event::MountRefused&>(), h);
    s.on(std::declval<const Event::LoadForecast&>(), h);
    s.on(std::declval<const Event::SettingWritten&>(), h);
    s.on(std::declval<const Event::HostEdited&>(), h);
    s.on(std::declval<const Event::TrialAnswered&>(), h);
    s.on(std::declval<const Event::RescueAnswered&>(), h);
    s.misrouted(m);
};

using EventRoutes = infra::AllRouted;

struct EventReplayRoutes {
    template <class A>
    static constexpr bool routed = std::is_same_v<A, Event::RequestRefused>;
};

template <class S>
concept EventReplaySink = requires(S& s, const Event& m, const Event::Head& h) {
    s.on(std::declval<const Event::RequestRefused&>(), h);
    s.misrouted(m);
};

}
