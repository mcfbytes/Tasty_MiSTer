// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "infra/error.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/vfs.h"

namespace mister::app::api {

class PathGate {
    TASTY_SEAT_RESIDENT(Api);

public:
    explicit PathGate(const svc::Vfs& vfs) noexcept : vfs_(vfs) {}

    enum class Under : std::uint8_t { Root, GamesFolder };

    [[nodiscard]] Ex<infra::PathText> admit(std::string_view path, Under under) const;

    [[nodiscard]] static bool names_a_core(std::string_view core) noexcept;

private:
    const svc::Vfs& vfs_;
};

}
