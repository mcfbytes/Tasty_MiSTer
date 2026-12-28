// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/i_replay_core.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace mister::cores::tas {

proto::FieldValue IReplayCore::SettingNeed::value_in(const proto::StatusWord& live) const noexcept {
    return live.field(field);
}

bool IReplayCore::SettingNeed::met_by(const proto::StatusWord& live) const noexcept {
    return allowed.contains(value_in(live));
}

std::optional<IReplayCore::SettingNeeds> IReplayCore::setting_needs_for(
    const MovieFacts& f,
    std::optional<RamFill> fill
) const noexcept {
    SettingNeeds needs = setting_needs(f);
    if (!fill)
        return needs;
    const auto ram = ram_fill_need(*fill);
    if (!ram)
        return std::nullopt;
    for (std::size_t i = 0; i < needs.n.size(); ++i) {
        if (needs.rows[i].name != ram->name)
            continue;
        needs.rows[i] = *ram;
        return needs;
    }
    needs.add(*ram);
    return needs;
}

std::optional<std::chrono::nanoseconds> IReplayCore::power_on_ns(
    const proto::StatusWord& live,
    const MovieFacts& f
) const noexcept {
    const PowerOn p = power_on(f);
    if (p.clocks.zero())
        return std::chrono::nanoseconds{0};
    constexpr unsigned kNibble = 4;
    if (!p.clock_hz.valid() || p.field.width > kNibble)
        return std::nullopt;
    if (p.field.valid() && !p.when.contains(live.field(p.field)))
        return std::chrono::nanoseconds{0};

    const auto ns = p.clocks.span(p.clock_hz);
    if (!ns || *ns > std::chrono::nanoseconds{std::numeric_limits<std::uint32_t>::max()})
        return std::nullopt;
    return ns;
}

}
