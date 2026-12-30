// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/disc/cue_mount.h"
#include "svc/disc/cue_policy.h"
#include "svc/disc/cue_program.h"

namespace mister::svc::disc {

class FileChainCueProgram final : public ICueProgram {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit FileChainCueProgram(const CuePolicy& policy) noexcept : policy_(policy) {}

private:
    [[nodiscard]] Ex<void> parse(std::string_view cue_path, const CueMount& m) const override;
    [[nodiscard]] bool pregap_in_own_file_() const override;

    CuePolicy policy_;
};

}
