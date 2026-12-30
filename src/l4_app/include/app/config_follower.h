// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/ui_boot_lends.h"
#include "svc/config_snapshot.h"

namespace mister::app {

class IConfigFollower {
public:
    virtual ~IConfigFollower() = default;

    virtual void latch(const svc::ConfigSnapshot& boot, const UiBootLends& lends) = 0;

    virtual void api_opened() noexcept = 0;

    virtual void follow(const svc::ConfigSnapshot& cfg) = 0;

protected:
    IConfigFollower() = default;
    IConfigFollower(const IConfigFollower&) = default;
    IConfigFollower& operator=(const IConfigFollower&) = default;
};

}
