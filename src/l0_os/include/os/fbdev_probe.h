// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/framebuffer.h"

namespace mister::os {

class IFbdevProbe {
public:
    struct Facts {
        Framebuffer::Window window;
        Framebuffer::Mode mode;
    };

    virtual ~IFbdevProbe() = default;
    [[nodiscard]] virtual Ex<Facts> read(const char* node) const = 0;

protected:
    IFbdevProbe() = default;
    IFbdevProbe(const IFbdevProbe&) = default;
    IFbdevProbe& operator=(const IFbdevProbe&) = default;
};

}
