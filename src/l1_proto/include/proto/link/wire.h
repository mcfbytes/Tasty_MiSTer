// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "hal/spi_transport.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/aux_value.h"
#include "proto/conf_switches.h"
#include "proto/fio_tenant.h"
#include "proto/link/link_line.h"
#include "proto/link/spi_fio_queue.h"
#include "proto/reset_terms.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "reactor/wire_token.h"

namespace mister::proto::link {

class Wire final : public reactor::IWireToken {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit Wire(
        hal::ISpiTransport& port,
        infra::OptRef<IFioTenant> tenant = {},
        std::uint32_t piece_words = SpiFioQueue::kPieceWords
    ) noexcept;
    Wire(const Wire&) = delete;
    Wire& operator=(const Wire&) = delete;

    [[nodiscard]] hal::ISpiTransport& port() noexcept { return port_; }

    [[nodiscard]] const hal::ISpiTransport& port() const noexcept { return port_; }

    [[nodiscard]] LinkLine& line() noexcept { return line_; }

    [[nodiscard]] const LinkLine& line() const noexcept { return line_; }

    [[nodiscard]] bool fits(SpiFioQueue::ActShape act) const noexcept;
    [[nodiscard]] std::size_t bracket_windows(std::size_t bytes) const noexcept;
    [[nodiscard]] Ex<void> submit(std::span<const SpiFioQueue::Bracket> act);
    [[nodiscard]] Ex<void> append(std::span<const SpiFioQueue::Bracket> act);
    [[nodiscard]] Ex<void> append_command(std::span<const hal::LinkWord> words);
    [[nodiscard]] FioWordCount upload_words(FileSize bytes) const noexcept;
    [[nodiscard]] Ex<FioWordCount> upload(
        WideIoIndex index,
        AuxValue address,
        std::span<std::uint8_t> into
    ) noexcept;
    [[nodiscard]] FioWordCount drain(FioWordCount budget_words) noexcept;
    [[nodiscard]] FioWordCount flush() noexcept;
    [[nodiscard]] bool take_window(LinkLine::Window w) noexcept;

    [[nodiscard]] Ex<bool> close_late();
    void abandon() noexcept;
    void drop_queued() noexcept;
    [[nodiscard]] bool queue_idle() const noexcept;
    [[nodiscard]] SpiFioQueue::Stats queue_stats() const noexcept;

    void declare_resets(const ResetTerms& terms) noexcept;

    void before_status(const StatusWord& sent, const StatusWord& next) noexcept;
    void before_buttons(ConfSwitches sent, ConfSwitches next) noexcept;
    void before_reset_line() noexcept;

private:
    hal::ISpiTransport& port_;
    LinkLine line_{};
    SpiFioQueue queue_;
};

[[nodiscard]] inline Wire& wire_of(reactor::IWireToken& token) noexcept {
    return static_cast<Wire&>(token);
}

}
