// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/status_word.h"
#include "svc/input/stick_place.h"

namespace mister::svc::input {

class IStickRouting {
public:
    virtual ~IStickRouting() = default;

    [[nodiscard]] virtual StickPlace route(
        StickPlace from,
        const proto::StatusWord& options
    ) const noexcept = 0;

protected:
    IStickRouting() = default;
    IStickRouting(const IStickRouting&) = default;
    IStickRouting& operator=(const IStickRouting&) = default;
};

}
