// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "cores/cd/cd_command_words.h"
#include "cores/cd/cd_dialect_ports.h"
#include "cores/cd/cd_engine.h"
#include "cores/cd/cd_wire_link.h"
#include "cores/cd/cd_wire_port.h"
#include "cores/cd/lent_disc.h"
#include "proto/image_sink.h"
#include "proto/link/wire.h"

namespace mister::cores::cd {

inline void run_command_round(
    CdWirePort& port,
    proto::link::Wire& wire,
    CdEngine& eng,
    LentDisc disc,
    proto::IImageSink& sink
) noexcept {
    const std::optional<CdCommandWords> cmd = port.read_command_edge(wire.port(), eng);
    CdWireLink link{port, wire, sink};
    CdDialectPorts p{disc, link};
    if (cmd) {
        if (auto r = eng.accept_command(*cmd, p); !r)
            port.count_fault();
    }
    eng.after_command_round();
}

}
