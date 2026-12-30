// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/transition.h"

namespace mister::ui {

struct PageCall;

template <class State>
class IHdActionOf {
public:
    virtual ~IHdActionOf() = default;

    virtual Transition on_yes(State& s, PageCall& at) = 0;

protected:
    IHdActionOf() = default;
    IHdActionOf(const IHdActionOf&) = default;
    IHdActionOf& operator=(const IHdActionOf&) = default;
};

}
