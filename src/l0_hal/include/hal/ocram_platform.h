// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::hal {

class IOcramPlatform {
public:
    virtual ~IOcramPlatform() = default;
    IOcramPlatform() = default;
    IOcramPlatform(const IOcramPlatform&) = delete;
    IOcramPlatform& operator=(const IOcramPlatform&) = delete;

protected:
    IOcramPlatform(IOcramPlatform&&) = default;
    IOcramPlatform& operator=(IOcramPlatform&&) = default;

public:
    [[nodiscard]] virtual bool f2h_bridge_released() const = 0;

    virtual void prepare_for_host_stores() = 0;

    [[nodiscard]] virtual Ex<bool> inherited_entry_on_record() const = 0;
};

}
