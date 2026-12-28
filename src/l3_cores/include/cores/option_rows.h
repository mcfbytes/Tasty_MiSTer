// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "cores/option_row.h"
#include "cores/option_row_view.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/types.h"

namespace mister::proto::link {
class Wire;
}

namespace mister::cores {

class IOptionRows {
public:
    virtual ~IOptionRows() = default;

    [[nodiscard]] virtual std::span<const OptionRow> option_rows() const noexcept = 0;

    [[nodiscard]] virtual OptionRowView option_view(proto::OptionRowIndex row) noexcept = 0;

    [[nodiscard]] virtual Ex<void> set_option(
        proto::link::Wire& wire,
        proto::OptionRowIndex row,
        proto::FieldValue choice
    ) = 0;

protected:
    IOptionRows() = default;
    IOptionRows(const IOptionRows&) = default;
    IOptionRows& operator=(const IOptionRows&) = default;
};

}
