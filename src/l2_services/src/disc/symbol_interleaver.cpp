// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/symbol_interleaver.h"

#include "svc/disc/subcode_interleaver.h"

namespace mister::svc::disc {

void SymbolInterleaver::shape(
    proto::Lba,
    std::span<std::byte, kFullFrameBytes> frame
) const noexcept {
    TASTY_SEAT_BODY(SymbolInterleaver);
    SubcodeInterleaver{}.shape(frame.subspan<kRawFrameBytes, kSubcodeBytes>());
}

}
