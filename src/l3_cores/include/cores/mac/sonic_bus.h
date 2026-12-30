// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "cores/mac/guest_address.h"

namespace mister::cores::mac {

class ISonicBus {
public:
    virtual ~ISonicBus() = default;

    virtual void begin() noexcept = 0;

    [[nodiscard]] virtual bool read(GuestAddress at, std::span<std::byte> out) noexcept = 0;

    [[nodiscard]] virtual bool read_descriptor(
        GuestAddress at,
        std::span<std::byte> out
    ) noexcept = 0;
    [[nodiscard]] virtual bool write(GuestAddress at, std::span<const std::byte> data) noexcept = 0;

    virtual void send(std::span<const std::byte> frame) noexcept = 0;

protected:
    ISonicBus() = default;
    ISonicBus(const ISonicBus&) = default;
    ISonicBus& operator=(const ISonicBus&) = default;
};

}
