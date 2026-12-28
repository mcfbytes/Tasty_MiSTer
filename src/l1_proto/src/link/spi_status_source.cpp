// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/spi_status_source.h"

#include "hal/selected.h"
#include "proto/uio_opcodes.h"

namespace mister::proto::link {

Ex<std::optional<StatusRead>> SpiStatusSource::take(
    hal::ISpiTransport& link,
    StatusChange held
) noexcept {
    TASTY_SEAT_BODY(SpiStatusSource);
    hal::Selected cs(link, hal::ChipSelect::Io);
    const auto head = link.transfer(word(UioOp::GetStatus));
    if (!head)
        return std::unexpected(head.error());
    const auto change = StatusChange::of_word(*head);
    if (!change || *change == held)
        return std::nullopt;
    StatusRead read{.change = *change, .words = {}};
    for (unsigned i = 0; i < StatusWord::kWords; ++i) {
        const auto w = link.transfer(hal::LinkWord{0});
        if (!w)
            return std::unexpected(w.error());
        read.words.words[i] = *w;
    }
    return std::optional<StatusRead>{read};
}

}
