// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/core_loading.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::app {

class ILinkTxReader;
struct EncoderRoles;
template <SeatTag Producer>
class LinkTxChannel;
}

namespace mister::proto {
class IResetFence;
}

namespace mister::cores {
class Core;
}

namespace mister::app {

struct LinkOpCtx {

    struct PeerRings {
        const LinkTxChannel<SeatTag::Ui>& ui;
        const LinkTxChannel<SeatTag::Input>& input;
    };

    const ILinkTxReader& tx;
    bool windows_closed = false;
    bool live = false;

    CoreLoading::Phase loading = CoreLoading::Phase::Off;

    bool core_ready = false;

    proto::IResetFence& fence;

    infra::OptRef<const EncoderRoles> roles{};

    infra::OptRef<cores::Core> core{};

    infra::OptRef<const PeerRings> peers{};
};

}
