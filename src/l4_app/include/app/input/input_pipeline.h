// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "app/input/input_build.h"
#include "app/input/input_decode.h"
#include "app/input/input_emit.h"
#include "app/input/input_key_counts.h"
#include "app/input/input_sample.h"
#include "os/clock.h"
#include "svc/input/input_service_counts.h"
#include "svc/input/input_service.h"
#include "svc/types.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app::input {

class InputPipeline {
    TASTY_SEAT_EXEMPT(boot);

public:
    InputPipeline(
        InputDecode::Fds fds,
        InputBuild& build,
        InputEmit& emit,
        svc::input::InputService service,
        const os::IClock& clock,
        InputDecode::Wiring decode_wiring
    ) noexcept;

    InputPipeline(const InputPipeline&) = delete;
    InputPipeline& operator=(const InputPipeline&) = delete;

    InputBuild& build() noexcept { return build_; }

    const InputBuild& build() const noexcept { return build_; }

    InputDecode& decode() noexcept { return decode_; }

    const InputDecode& decode() const noexcept { return decode_; }

    InputEmit& emit() noexcept { return emit_; }

    const InputEmit& emit() const noexcept { return emit_; }

    svc::input::InputService& service() noexcept { return service_; }

    const svc::input::InputService& service() const noexcept { return service_; }

    void latch_rules() noexcept { decode_.latch_rules(); }

    const InputSample& sample() const noexcept { return sample_; }

private:
    InputBuild& build_;
    InputEmit& emit_;
    svc::input::InputService service_;
    InputDecode decode_;
    const InputSample sample_;
};

struct InputStats {
    infra::Tally rounds{};
    infra::Tally rt_rounds{};
    infra::Tally events{};
    infra::Tally keys_published{};
    infra::Tally keys_emitted{};
    infra::Tally mouse_packets{};
    infra::Tally kicks{};
    infra::Tally enumerate_failures{};
    infra::Tally rt_errors{};
    infra::Tally fd_evictions{};
    infra::Tally edge_resets{};

    infra::Tally devices{};
    infra::Tally registered{};
    svc::JoyMask joy_seen{};
    svc::PlayerMask joy_players{};
    infra::Tally captures{};

    svc::input::InputServiceCounts service{};
    infra::Tally rejected{};

    InputKeyCounts keys{};
};

InputStats collect_input_stats(const InputSample& s, const InputBuild::Counts& b) noexcept;

}
