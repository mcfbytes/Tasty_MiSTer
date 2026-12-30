// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>
#include <span>

#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::app::capture {

class DeflateStream {
    TASTY_SEAT_EXEMPT(component);

public:
    DeflateStream() noexcept;
    ~DeflateStream();
    DeflateStream(const DeflateStream&) = delete;
    DeflateStream& operator=(const DeflateStream&) = delete;

    [[nodiscard]] bool open() noexcept;
    void close() noexcept;

    [[nodiscard]] bool is_open() const noexcept { return stream_ != nullptr; }

    [[nodiscard]] bool reset() noexcept;

    [[nodiscard]] std::span<const std::byte> flush(
        std::span<const std::byte> in,
        std::span<std::byte> out
    ) noexcept;

private:
    class Stream;
    std::unique_ptr<Stream> stream_;
};

}
