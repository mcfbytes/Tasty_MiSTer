// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "infra/seat.h"
#include "os/process_title.h"

namespace mister::fw {

struct BootParts;
struct Ground;
class ModeFront;

enum class FatalPath : std::uint8_t { Clear, Held };

class ModeWires {
    TASTY_SEAT_EXEMPT(boot);

public:
    ModeWires() = default;
    ModeWires(const ModeWires&) = delete;
    ModeWires& operator=(const ModeWires&) = delete;
    virtual ~ModeWires() = default;

    [[nodiscard]] virtual std::unique_ptr<ModeFront> front(
        const BootParts& plat,
        Ground& ground,
        std::optional<os::ProcessTitle> title
    ) = 0;
    [[nodiscard]] virtual FatalPath fatal_path() const noexcept = 0;
};

}
