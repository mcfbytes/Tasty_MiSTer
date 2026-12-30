// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/wire.h"

#include "infra/prelude.h"
#include "proto/link/fio_bracket.h"

namespace mister::proto::link {

Wire::Wire(
    hal::ISpiTransport& port,
    infra::OptRef<IFioTenant> tenant,
    std::uint32_t piece_words
) noexcept
    : port_(port),
      queue_(piece_words, tenant) {}

bool Wire::fits(SpiFioQueue::ActShape act) const noexcept {
    return queue_.fits(act);
}

std::size_t Wire::bracket_windows(std::size_t bytes) const noexcept {
    return queue_.bracket_windows(port_.width(), bytes);
}

Ex<void> Wire::submit(std::span<const SpiFioQueue::Bracket> act) {
    return queue_.submit(port_.width(), act);
}

Ex<void> Wire::append(std::span<const SpiFioQueue::Bracket> act) {
    return queue_.append(port_.width(), act);
}

Ex<void> Wire::append_command(std::span<const hal::LinkWord> words) {
    return queue_.append_command(words);
}

FioWordCount Wire::upload_words(FileSize bytes) const noexcept {
    return queue_.upload_words(port_.width(), bytes);
}

Ex<FioWordCount> Wire::upload(
    WideIoIndex index,
    AuxValue address,
    std::span<std::uint8_t> into
) noexcept {
    return queue_.upload(*this, index, address, into);
}

FioWordCount Wire::drain(FioWordCount budget_words) noexcept {
    return queue_.drain(*this, budget_words);
}

FioWordCount Wire::flush() noexcept {
    return queue_.flush(*this);
}

bool Wire::take_window(LinkLine::Window w) noexcept {
    return queue_.take_window(*this, w);
}

Ex<bool> Wire::close_late() {
    if (!line_.take_late_close())
        return false;
    const Ex<bool> acked = FioBracket::close_late(port_);
    line_.note(port_, LinkLine::Word::Download);
    if (!acked)
        return std::unexpected(acked.error());
    return true;
}

void Wire::abandon() noexcept {
    queue_.abandon(*this);
}

void Wire::drop_queued() noexcept {
    queue_.drop_queued(*this);
}

bool Wire::queue_idle() const noexcept {
    return queue_.idle();
}

SpiFioQueue::Stats Wire::queue_stats() const noexcept {
    return queue_.stats();
}

void Wire::declare_resets(const ResetTerms& terms) noexcept {
    queue_.declare_resets(terms);
}

void Wire::before_status(const StatusWord& sent, const StatusWord& next) noexcept {
    queue_.before_status(*this, sent, next);
}

void Wire::before_buttons(ConfSwitches sent, ConfSwitches next) noexcept {
    queue_.before_buttons(*this, sent, next);
}

void Wire::before_reset_line() noexcept {
    queue_.before_reset_line(*this);
}

}
