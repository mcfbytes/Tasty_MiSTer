// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "infra/seat.h"
#include "proto/types.h"
#include "svc/blank_save.h"

namespace mister::svc {

class CopyOverlap {
    TASTY_SEAT_RESIDENT(Io);

public:
    void feed(std::span<const std::byte> older, std::span<const std::byte> newer) noexcept {
        TASTY_SEAT_BODY(CopyOverlap);
        for (std::size_t i = 0; i < older.size(); ++i) {
            if (is_erased_value(older[i]))
                continue;
            const bool held = i < newer.size() && newer[i] == older[i];
            (held ? held_ : gone_) += kByte;
        }
    }

    [[nodiscard]] bool mostly_gone() const noexcept { return gone_ > held_; }

private:
    static constexpr proto::FileSize kByte{1};

    proto::FileSize held_{};
    proto::FileSize gone_{};
};

}
