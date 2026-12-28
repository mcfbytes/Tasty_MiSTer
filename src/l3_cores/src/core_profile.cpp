// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/core_profile.h"

#include <cstring>

#include "cores/core_folders.h"
#include "infra/prelude.h"

namespace mister::cores {

[[nodiscard]] Ex<void> assert_services_match_census(
    const CoreProfile& p,
    std::span<const LinkDecoderDecl> census_rows
) {
    if (p.services.size() != census_rows.size()) {
        return std::unexpected(
            Error{Errc::negotiation, ERR_SITE(), static_cast<std::uint32_t>(p.services.size())}
        );
    }
    for (std::size_t i = 0; i < census_rows.size(); ++i) {
        const LinkDecoderDecl& a = p.services[i];
        const LinkDecoderDecl& b = census_rows[i];
        const bool same_name = (a.name == b.name)
            || (a.name && b.name && std::strcmp(a.name, b.name) == 0);
        if (!same_name
            || a.cause != b.cause
            || a.period != b.period
            || a.round_claim != b.round_claim) {
            return std::unexpected(
                Error{Errc::negotiation, ERR_SITE(), static_cast<std::uint32_t>(i)}
            );
        }
    }
    return {};
}

CoreFolders CoreFolders::of_row(const CoreProfile& profile) noexcept {
    return of({.own = profile.name}, profile.home_dir);
}

CoreFolders CoreFolders::or_of(const CoreProfile& profile) const noexcept {
    return save.empty() ? of_row(profile) : *this;
}

}
