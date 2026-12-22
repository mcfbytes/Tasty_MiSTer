// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_shell.h"

#include "infra/prelude.h"

namespace mister::boards::agilex5 {

hal::RegWord ShellPort::magic(hal::BlockView<ShellPage> page) noexcept {
    return page.word(ShellPage::at(kMagicAt));
}

hal::RegWord ShellPort::gen(hal::BlockView<ShellPage> page) noexcept {
    return page.word(ShellPage::at(kGenAt));
}

hal::RegWord ShellPort::caps() const noexcept {
    return page_.word(ShellPage::at(map_.caps));
}

hal::RegWord ShellPort::pair_magic() const noexcept {
    return page_.word(ShellPage::at(map_.pair_magic));
}

hal::RegWord ShellPort::pair_stat() const noexcept {
    return page_.word(ShellPage::at(map_.pair_stat));
}

hal::RegWord ShellPort::ticks() const noexcept {
    return page_.word(ShellPage::at(map_.ticks));
}

Ex<void> ShellPort::measure(
    hal::RefClockHz refclk,
    const os::IClock& clock,
    os::IDelay& delay
) const noexcept {
    TASTY_SEAT_BODY(ShellPort);
    const auto from = clock.now();
    const hal::RegWord first = ticks();
    delay.sleep_for(ShellBounds::kMeasureInterval);
    const hal::RegWord last = ticks();
    const auto elapsed = clock.now() - from;
    const hal::TickSpan span = last.ticks_since(first);
    if (!refclk.accepts(span, elapsed, ShellBounds::kRateTolerance))
        return std::unexpected(span.refusal(Errc::negotiation, ERR_SITE()));
    return {};
}

Ex<void> ShellPort::release(os::IDelay& delay) const noexcept {
    TASTY_SEAT_BODY(ShellPort);
    page_.store(ShellPage::at(map_.fabric_ctrl), ShellWords::kRelease);
    return await_(ShellWords::kStatReleased, ShellBounds::kReleaseBound, delay);
}

void ShellPort::run() const noexcept {
    TASTY_SEAT_BODY(ShellPort);
    page_.store(ShellPage::at(map_.ddr_ctrl), ShellWords::kRun);
}

Ex<void> ShellPort::stop_ddr(os::IDelay& delay) const noexcept {
    TASTY_SEAT_BODY(ShellPort);
    page_.store(ShellPage::at(map_.ddr_ctrl), ShellWords::kStop);
    return await_(ShellWords::kStatDdrIdle, ShellBounds::kDdrIdleBound, delay);
}

CramState ShellPort::cram() const noexcept {
    if (stat_has_(ShellWords::kStatCramFail))
        return CramState::Failed;
    return stat_has_(ShellWords::kStatCramReady) ? CramState::Ready : CramState::Pending;
}

bool ShellPort::stat_has_(hal::RegWord bit) const noexcept {
    return page_.word(ShellPage::at(map_.stat)).intersects(bit);
}

Ex<void> ShellPort::await_(
    hal::RegWord bit,
    std::chrono::microseconds bound,
    os::IDelay& delay
) const noexcept {
    for (std::chrono::microseconds slept{}; !stat_has_(bit); slept += ShellBounds::kPoll) {
        if (slept >= bound)
            return std::unexpected(bit.refusal(Errc::timeout, ERR_SITE()));
        delay.sleep_for(ShellBounds::kPoll);
    }
    return {};
}

[[nodiscard]] Ex<ShellPort> probe_shell(
    hal::BlockView<ShellPage> page,
    std::span<const ShellMap> maps,
    hal::LwMapGeneration expected
) noexcept {
    const hal::RegWord magic = ShellPort::magic(page);
    if (magic != ShellWords::kMagic)
        return std::unexpected(magic.refusal(Errc::negotiation, ERR_SITE()));
    const hal::RegWord gen = ShellPort::gen(page);
    const auto found = ShellWords::map_generation(gen);
    const auto map = found ? map_of(maps, *found) : std::nullopt;
    if (!map || !(map->gen == expected))
        return std::unexpected(gen.refusal(Errc::negotiation, ERR_SITE()));
    const ShellPort port{page, *map};
    const hal::RegWord pair = port.pair_magic();
    if (!ShellWords::pair_magic_ok(pair))
        return std::unexpected(pair.refusal(Errc::negotiation, ERR_SITE()));
    return port;
}

}
