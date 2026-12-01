// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <variant>

#include "boards/agilex5/agilex5_load_token.h"
#include "boards/agilex5/agilex5_settled_load.h"
#include "boards/agilex5/agilex5_programmer.h"
#include "hal/fabric_witness.h"
#include "hal/fact.h"
#include "hal/loader_decl.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/delay.h"

namespace mister::boards::agilex5 {

struct ThisLoad {};

struct Inherited {
    SettledLoad read;
};

using MintReason = std::variant<ThisLoad, Inherited>;
static_assert(std::variant_size_v<MintReason> == 2);

class FabricReach final : public hal::FabricWitness {
    TASTY_SEAT_RESIDENT(Main);

public:
    FabricReach(
        const Programmer& programmer,
        const hal::LoaderDecl& loader,
        const os::IClock& clock,
        os::IDelay& delay
    ) noexcept;
    FabricReach(const FabricReach&) = delete;
    FabricReach& operator=(const FabricReach&) = delete;

    [[nodiscard]] Ex<hal::FabricReachable> attest(const MintReason& why);

private:
    const Programmer& programmer_;
    hal::Fact<std::chrono::milliseconds> quiesce_;
    hal::Fact<std::chrono::milliseconds> settle_;
    const os::IClock& clock_;
    os::IDelay& delay_;
};

}
