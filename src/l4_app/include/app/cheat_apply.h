// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/cheat_call.h"
#include "app/tx_digest_cell.h"

namespace mister::cores {
class Core;
}

namespace mister::proto::link {
class Wire;
}

namespace mister::app {

class ICheatApply {
public:
    virtual ~ICheatApply() = default;

    virtual void content_loaded(
        proto::link::Wire& wire,
        cores::Core& core,
        const TxDigest& loaded
    ) noexcept = 0;

    [[nodiscard]] virtual bool apply_cheats_counted(
        proto::link::Wire& wire,
        const CheatCall& call
    ) noexcept = 0;

    virtual void resume_feed(proto::link::Wire& wire) noexcept = 0;

    virtual void abandon_feed(proto::link::Wire& wire) noexcept = 0;

protected:
    ICheatApply() = default;
    ICheatApply(const ICheatApply&) = default;
    ICheatApply& operator=(const ICheatApply&) = default;
};

}
