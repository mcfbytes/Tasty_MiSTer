// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

#include "infra/error.h"
#include "hal/types.h"
#include "infra/prelude.h"
#include "proto/link_frame.h"
#include "proto/status_bit.h"
#include "proto/status_edit.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "infra/seat.h"

namespace mister::proto::link {

class Wire;

class StatusRegister {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr unsigned kWords = StatusWord::kWords;

    void write(const StatusEdit& edit) noexcept;

    void adopt(const StatusWord& word) noexcept;

    [[nodiscard]] Ex<void> flush(Wire& wire, ILinkFrame& frame);

    bool dirty() const noexcept { return dirty_; }

    hal::LinkWord word(unsigned i) const { return shadow_.words[i]; }

    [[nodiscard]] StatusWord value() const noexcept;

private:
    StatusWord shadow_{};
    bool dirty_ = false;
    StatusWord sent_{};
};

static_assert(
    sizeof(StatusWord) == StatusRegister::kWords * sizeof(std::uint16_t),
    "the cell IS the register's word array; a padded or resized "
    "payload would silently drop the high bits the cell exists for"
);
static_assert(StatusWord::kWords == StatusRegister::kWords);

}
