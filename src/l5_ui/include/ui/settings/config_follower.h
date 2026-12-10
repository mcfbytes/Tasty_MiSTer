// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/config_snapshot.h"

namespace mister::ui {

class IConfigFollower {
public:
    virtual ~IConfigFollower() = default;

    virtual void follow(const svc::ConfigSnapshot& cfg) = 0;

protected:
    IConfigFollower() = default;
    IConfigFollower(const IConfigFollower&) = default;
    IConfigFollower& operator=(const IConfigFollower&) = default;
};

}
