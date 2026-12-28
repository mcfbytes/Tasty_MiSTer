// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/session_params.h"
#include "proto/types.h"

namespace mister::proto::link {
class Wire;
}

namespace mister::proto {

class IImageSink {
public:
    virtual ~IImageSink() = default;

    [[nodiscard]] virtual Ex<void> begin(
        link::Wire& wire,
        WideIoIndex index,
        const SessionParams& params
    ) = 0;
    [[nodiscard]] virtual Ex<void> write(link::Wire& wire, std::span<const std::uint8_t> data) = 0;
    [[nodiscard]] virtual Ex<void> end(link::Wire& wire) = 0;

    [[nodiscard]] virtual Ex<std::size_t> write_taken(
        link::Wire& wire,
        std::span<const std::uint8_t> data
    ) {
        return write(wire, data).transform([n = data.size()]() noexcept { return n; });
    }

protected:
    IImageSink() = default;
    IImageSink(const IImageSink&) = default;
    IImageSink& operator=(const IImageSink&) = default;
};

}
