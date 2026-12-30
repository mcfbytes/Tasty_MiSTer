// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/input_stats.h"

#include "app/input/input_decode.h"
#include "app/input/input_emit.h"

namespace mister::app::input {

InputStats collect_input_stats(const InputSample& s, const InputBuild::Counts& b) noexcept {
    InputStats out{};
    if (s.decode) {
        const InputDecode::Counts d = s.decode->sample().value;
        out.rounds = d.rounds;
        out.events = d.events;
        out.keys_published = d.keys_published;
        out.keys_emitted = d.keys_emitted;
        out.mouse_packets = d.mouse_packets;
        out.kicks = d.kicks;
        out.fd_evictions = d.fd_evictions;
        out.registered = d.registered;
        out.joy_seen = d.joy_seen;
        out.joy_players = d.joy_players;
        out.captures = d.captures;
        out.keys = d.keys;
        out.service = d.service;
    }
    out.enumerate_failures = b.enumerate_failures;
    out.devices = b.devices;
    out.rejected = b.rejected;
    if (s.emit) {
        const InputEmit::Counts e = s.emit->sample().value;
        out.rt_rounds = e.rt_rounds;
        out.rt_errors = e.rt_errors;
        out.edge_resets = e.edge_resets;
    }
    return out;
}

}
