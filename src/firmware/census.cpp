// SPDX-License-Identifier: GPL-3.0-or-later
#include "census.h"

#include "cores/doc_census.h"
#include "cores/registry.h"
#include "infra/prelude.h"

namespace mister::fw {

[[nodiscard]] Ex<void> verify_census() {
    const std::span<const cores::CoreFactory> table = cores::core_table();
    const std::span<const cores::DocCensus> docs = cores::doc_census();

    for (std::size_t i = 0; i < table.size(); ++i) {
        const cores::CoreProfile& p = table[i].profile;
        if (p.services.empty())
            continue;
        const cores::DocCensus* doc = nullptr;
        for (const cores::DocCensus& d : docs) {
            if (&d.profile == &p) {
                doc = &d;
                break;
            }
        }
        if (doc == nullptr) {
            return std::unexpected(
                Error{Errc::negotiation, ERR_SITE(), static_cast<std::uint32_t>(i)}
            );
        }
        if (auto r = cores::assert_services_match_census(p, doc->rows); !r) {
            return r;
        }
    }

    for (std::size_t i = 0; i < docs.size(); ++i) {
        bool found = false;
        for (const cores::CoreFactory& f : table) {
            if (&f.profile == &docs[i].profile) {
                found = true;
                break;
            }
        }
        if (!found) {
            return std::unexpected(
                Error{Errc::negotiation, ERR_SITE(), static_cast<std::uint32_t>(i)}
            );
        }
    }
    return {};
}

}
