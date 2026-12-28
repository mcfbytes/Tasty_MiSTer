// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::reactor {

class IWireToken {
protected:
    IWireToken() = default;
    IWireToken(const IWireToken&) = default;
    IWireToken& operator=(const IWireToken&) = default;
    ~IWireToken() = default;
};

}
