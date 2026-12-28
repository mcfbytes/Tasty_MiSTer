// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>
#include <type_traits>

#include "infra/ascii.h"
#include "infra/fixed_str.h"

namespace mister::cores {

struct CoreProfile;

using FolderName = infra::FixedStr<32, infra::StrFit::Clip>;

struct CoreFolders {
    FolderName save{};
    FolderName home{};
    FolderName former{};

    struct Names {
        std::string_view own{};
        std::string_view moved{};
    };

    [[nodiscard]] static constexpr CoreFolders of(
        const Names& names,
        std::string_view home_dir
    ) noexcept {
        CoreFolders f;
        const auto [own, moved] = names;
        const std::string_view name = moved.empty() ? own : moved;
        f.save.assign(name);
        f.home.assign(!home_dir.empty() && infra::ieq(name, own) ? home_dir : name);
        f.former.assign(own);
        if (f.former == f.save)
            f.former.clear();
        return f;
    }

    [[nodiscard]] static CoreFolders of_row(const CoreProfile& profile) noexcept;

    [[nodiscard]] CoreFolders or_of(const CoreProfile& profile) const noexcept;
};

static_assert(std::is_trivially_copyable_v<CoreFolders>);

}
