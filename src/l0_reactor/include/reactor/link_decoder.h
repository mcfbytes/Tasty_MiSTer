// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/tally.h"

namespace mister::reactor {

struct CoreState;
class IWireToken;

class ILinkDecoder {
public:
    virtual void service(CoreState& core, IWireToken& wire) const = 0;

    virtual constexpr bool active() const { return true; }

    virtual infra::Tally claim_count() const { return {}; }

    ILinkDecoder(const ILinkDecoder&) = delete;
    ILinkDecoder& operator=(const ILinkDecoder&) = delete;

protected:
    constexpr ILinkDecoder() noexcept = default;
    ~ILinkDecoder() = default;
};

}
