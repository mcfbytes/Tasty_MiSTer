// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include "app/pcm/companion_host.h"
#include "app/companion_walk.h"
#include "app/negotiated_core.h"
#include "app/owner_tally.h"
#include "app/servant_gens.h"
#include "cores/companion.h"
#include "hal/types.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class CompanionSlot {
    TASTY_SEAT_RESIDENT(Main);

public:
    CompanionSlot(
        const svc::Vfs& vfs,
        hal::FabricAddr fabric_base,
        infra::OptRef<pcm::CompanionHost::Binds> binds
    ) noexcept
        : vfs_(vfs),
          fabric_base_(fabric_base),
          binds_(binds) {}

    CompanionSlot(const CompanionSlot&) = delete;
    CompanionSlot& operator=(const CompanionSlot&) = delete;

    void make(const NegotiatedCore& negotiated, OwnerTally& tally);
    void withdraw(OwnerTally& tally) noexcept;

    [[nodiscard]] bool present() const noexcept { return companion_ != nullptr; }

    [[nodiscard]] Ex<CompanionWalk> plan(
        std::string_view path,
        const NegotiatedCore& negotiated,
        ServantGens& gens
    );

private:
    const svc::Vfs& vfs_;
    hal::FabricAddr fabric_base_;
    infra::OptRef<pcm::CompanionHost::Binds> binds_;
    std::unique_ptr<cores::ICompanion> companion_{};
    bool attached_ = false;
};

}
