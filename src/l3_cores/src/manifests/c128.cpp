// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/manifests/c128.h"

#include "cores/c64/c64_core.h"
#include "proto/reset_terms.h"
#include "proto/status_bit.h"
#include "proto/status_word.h"

namespace mister::cores::manifests {

std::unique_ptr<Core> make_c128(const CoreProfile& p, const CoreGrant& g) {
    return std::make_unique<c64::C64Core>(p, g.services, kC128ResetTerms);
}

static_assert(
    kC128ResetTerms.status_trips({}, proto::StatusWord{}.with(proto::StatusBit{123}, true))
        && kC128ResetTerms.status_trips({}, proto::StatusWord{}.with(c64::kDetachResetBit, true)),
    "c128.sv: the core is in reset while status[0], [17] or [123] is set"
);
static_assert(
    kC128.host_bits.size() == 1
        && host_pulses(kC128.host_bits, HostFact::SaveUploadTrigger, proto::StatusBit{61}),
    "c128.sv: ezfl_save = status[61] | ..., the C64's Save cartridge row"
);
static_assert(
    kC128.largest_save == c64::kEasyFlashImageBytes,
    "the storage seat's image buffer holds the whole framed image"
);

}
