// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <vector>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/tally.h"

namespace mister::app::capture {

class IFrameSource {
public:
    virtual ~IFrameSource() = default;

    struct Frame {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::vector<std::uint8_t> rgb;
    };

    struct Counts {
        infra::Tally captures{};
        infra::Tally refused{};
        infra::Tally torn{};
    };

    [[nodiscard]] virtual Ex<Frame> capture(bool scaled) = 0;

    [[nodiscard]] virtual Counts counts() const noexcept = 0;

protected:
    IFrameSource() = default;
    IFrameSource(const IFrameSource&) = default;
    IFrameSource& operator=(const IFrameSource&) = default;
};

}
