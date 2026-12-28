// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/mt32_sysex.h"

namespace mister::app {

class IMt32Link {
public:
    virtual ~IMt32Link() = default;
    IMt32Link(const IMt32Link&) = delete;
    IMt32Link& operator=(const IMt32Link&) = delete;

    [[nodiscard]] virtual bool listening() const = 0;

    [[nodiscard]] virtual bool sysex(const Mt32SysEx& message) = 0;

protected:
    IMt32Link() = default;
};

}
