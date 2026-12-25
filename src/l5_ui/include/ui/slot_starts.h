// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "proto/types.h"

namespace mister::ui {

class SlotStarts final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] std::string_view get(
        proto::BindGeneration gen,
        proto::FileRowId row
    ) const noexcept;

    [[nodiscard]] std::optional<std::string_view> touched(
        proto::BindGeneration gen,
        proto::FileRowId row
    ) const noexcept;
    void set(proto::BindGeneration gen, proto::FileRowId row, std::string_view path);

    void forget(proto::BindGeneration gen, proto::FileRowId row);

private:
    struct Slot {
        proto::FileRowId row;
        std::string path;
    };

    proto::BindGeneration gen_{};
    std::vector<Slot> slots_;
};

}
