// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/proven_lw.h"
#include "hal/reg_block.h"
#include "hal/lw_view_count.h"
#include "hal/lw_view_keep.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/map_length.h"

namespace mister::hal {

class ILwViewLender;

class LwViewHold {
    TASTY_SEAT_RESIDENT(Main);

public:
    LwViewHold() noexcept = default;
    LwViewHold(const LwViewHold& o) noexcept;
    LwViewHold& operator=(const LwViewHold& o) noexcept;
    LwViewHold(LwViewHold&& o) noexcept;
    LwViewHold& operator=(LwViewHold&& o) noexcept;
    ~LwViewHold();

    [[nodiscard]] bool held() const noexcept { return static_cast<bool>(lw_); }

    [[nodiscard]] os::MapLength mapped() const noexcept;

    [[nodiscard]] Ex<reg::Block> at(LwOffset off, LwExtent len) const noexcept;

    [[nodiscard]] KeptView kept() const;

private:
    friend class ILwViewLender;
    LwViewHold(const ProvenLw& lw, LwViewCount& count) noexcept;
    void take_() noexcept;
    void give_back_() noexcept;
    infra::OptRef<const ProvenLw> lw_{};
    infra::OptRef<LwViewCount> count_{};
};

}
