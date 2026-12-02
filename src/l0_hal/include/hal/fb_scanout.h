// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/fb_picture.h"
#include "hal/fb_scanout_caps.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::hal {

class IFbScanout {
public:
    virtual ~IFbScanout() = default;

    [[nodiscard]] virtual Ex<void> show(const FbPicture& picture) = 0;

    [[nodiscard]] virtual Ex<void> show_core() = 0;

    [[nodiscard]] virtual const FbScanoutCaps& caps() const noexcept = 0;

protected:
    IFbScanout() = default;
    IFbScanout(const IFbScanout&) = default;
    IFbScanout& operator=(const IFbScanout&) = default;
};

}
