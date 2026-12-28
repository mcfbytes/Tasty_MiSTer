// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/x86_boot_loader.h"

#include <string>

#include "cores/window_spot.h"
#include "infra/prelude.h"
#include "svc/games_home.h"
#include "svc/vfs.h"

namespace mister::cores::x86 {

Ex<LoadPlan> X86BootLoader::plan(const LoadAsk& ask, const proto::StatusWord&) {
    TASTY_SEAT_BODY(X86BootLoader);
    LoadPlan p{};
    if (!ask.disc) {
        p.count = 1;
        p.rows[0] = TransferRow{.index = ask.index};
        return p;
    }
    const std::string home = svc::find_games_dir(home_.view(), vfs_);
    for (std::size_t i = 0; i < kShadow.size(); ++i) {
        const UmaRow& u = kShadow[i];
        TransferRow r{
            .dest = RowDest::Window,
            .index = ask.index,
            .place = WindowSpot{.slot = kGuestMemory, .offset = u.guest_at},
            .bracket = RowBracket::None,
            .fill = u.fill
        };
        if (u.rom.empty()) {
            r.extent = u.bytes;
        } else {
            auto found = vfs_.find_in({.dir = home, .name = u.rom});
            if (!found)
                continue;
            auto f = vfs_.open(*found, svc::OpenMode::ReadWhole);
            const auto size = f ? (*f)->size() : Ex<svc::FileSize>{std::unexpected(f.error())};
            if (!size || size->empty())
                continue;
            r.source = std::move(*found);
            r.set_file_extent(*size, *size);
        }
        p.rows[p.count++] = std::move(r);
    }
    return p;
}

Ex<void> X86BootLoader::finish(infra::OptRef<ICoreWindow>) {
    TASTY_SEAT_BODY(X86BootLoader);
    return {};
}

}
