// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/owner_io.h"
#include "cores/ladder_host.h"
#include "infra/prelude.h"

namespace mister::app {

class IRungHost : public cores::ILadderHost {
public:
    [[nodiscard]] virtual OwnerIo& io() noexcept = 0;

protected:
    IRungHost() = default;
    IRungHost(const IRungHost&) = default;
    IRungHost& operator=(const IRungHost&) = default;
};

}
