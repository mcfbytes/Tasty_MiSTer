// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

#include "cores/romset_alias_source.h"
#include "cores/neogeo/romset_index.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::cores::neogeo {

class NeoGeoAliasSource final : public IRomsetAliasSource {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::uint64_t kDocMaxBytes = 1u << 20;

    [[nodiscard]] RomsetAlias query(
        IRomsetFiles& files,
        BrowseDirs dirs,
        EntryLookup entry
    ) override;

    infra::Tally index_scans() const noexcept { return scans_; }

private:
    void ensure_index(IRomsetFiles& files, BrowseDirs dirs);

    std::string indexed_dir_;
    bool indexed_ = false;
    neogeo::RomsetIndex index_;
    infra::Tally scans_{};
};

}
