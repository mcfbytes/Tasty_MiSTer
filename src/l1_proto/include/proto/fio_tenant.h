// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::proto::link {
class Wire;
}

namespace mister::proto {

class IFioTenant {
public:
    virtual ~IFioTenant() = default;
    IFioTenant() = default;
    IFioTenant(const IFioTenant&) = delete;
    IFioTenant& operator=(const IFioTenant&) = delete;

    virtual void yield_to_reset(link::Wire& wire) noexcept = 0;

protected:
    IFioTenant(IFioTenant&&) = default;
    IFioTenant& operator=(IFioTenant&&) = default;
};

}
