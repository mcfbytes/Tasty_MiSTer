// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/load_refusal.h"

namespace mister::hal {

class ILoadRefusalSink {
public:
    virtual void refused(LoadRefusal why) noexcept = 0;

protected:
    ILoadRefusalSink() = default;
    ILoadRefusalSink(const ILoadRefusalSink&) = default;
    ILoadRefusalSink& operator=(const ILoadRefusalSink&) = default;
    ~ILoadRefusalSink() = default;
};

}
