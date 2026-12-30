// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "infra/seat.h"
#include "proto/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores {

struct DiscFolderRule {
    TASTY_SEAT_EXEMPT(const_shared);

    enum class Reach : std::uint8_t { Folder, Tree };

    proto::IoIndex slot{};
    Reach reach = Reach::Folder;

    [[nodiscard]] bool asks(
        const svc::Vfs& vfs,
        std::string_view running,
        std::string_view picked
    ) const;

    [[nodiscard]] static bool same_folder(
        const svc::Vfs& vfs,
        std::string_view last_dir,
        std::string_view image
    );
    [[nodiscard]] static bool in_tree(
        const svc::Vfs& vfs,
        std::string_view last_dir,
        std::string_view image
    );

    [[nodiscard]] static bool one_game(
        const svc::Vfs& vfs,
        std::string_view running,
        std::string_view picked
    );

    [[nodiscard]] static bool declined(const svc::Vfs& vfs, std::string_view dir);
};

}
