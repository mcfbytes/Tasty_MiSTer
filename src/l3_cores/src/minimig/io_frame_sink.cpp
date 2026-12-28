// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/io_frame_sink.h"

#include "cores/minimig/io_frame_sink_op.h"
#include "hal/selected.h"
#include "hal/spi_transport.h"
#include "hal/types.h"
#include "proto/link/wire.h"

namespace mister::cores::minimig {

Ex<void> IoFrameSink::begin(proto::link::Wire&, proto::WideIoIndex, const proto::SessionParams&) {
    TASTY_SEAT_BODY(IoFrameSink);
    return {};
}

Ex<void> IoFrameSink::write(proto::link::Wire& wire, std::span<const std::uint8_t> data) {
    TASTY_SEAT_BODY(IoFrameSink);

    const bool whole = !data.empty() && data.size() % sizeof(hal::LinkWord) == 0;
    if (!whole || !opens_frame(hal::LinkWord::load_le(data.first<sizeof(hal::LinkWord)>()))) {
        tally_.refused.add();
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    hal::ISpiTransport& link = wire.port();
    hal::Selected cs(link, hal::ChipSelect::Io);
    for (; !data.empty(); data = data.subspan(sizeof(hal::LinkWord))) {
        if (auto r = link.transfer(hal::LinkWord::load_le(data.first<sizeof(hal::LinkWord)>()));
            !r) {
            tally_.faults.add();
            return std::unexpected(r.error());
        }
    }
    tally_.frames.add();
    return {};
}

Ex<void> IoFrameSink::end(proto::link::Wire&) {
    TASTY_SEAT_BODY(IoFrameSink);
    return {};
}

}
