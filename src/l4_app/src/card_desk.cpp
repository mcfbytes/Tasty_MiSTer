// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/card_desk.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "infra/byte_view.h"
#include "svc/card_dirs.h"
#include "svc/vfs.h"

namespace mister::app {

Ex<PathText> CardDesk::make(const cores::CardRow& row, const Naming& names) {
    TASTY_SEAT_BODY(CardDesk);
    for (unsigned n = 1; n <= kNames; ++n) {
        std::string file{names.name};
        if (n > 1)
            file += "_" + std::to_string(n);
        file += row.extension;
        PathText path{};
        if (!path.assign(svc::card_rel({svc::kSavesDir, names.folder, file})))
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
        if (vfs_.probe().name_kind(path.view()) != svc::StorageProbe::NameKind::Absent)
            continue;
        const std::vector<std::byte> blank = row.bytes.zeroed<std::vector<std::byte>>();
        if (auto r = card_.replace_file(path.view(), blank); !r)
            return std::unexpected(r.error());
        return path;
    }
    return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
}

Ex<void> CardDesk::remember(
    const RememberedStem& stem,
    proto::FileRowId row,
    std::string_view path
) {
    TASTY_SEAT_BODY(CardDesk);
    if (stem.empty())
        return std::unexpected(row.index.refusal(Errc::not_found, ERR_SITE()));
    std::array<std::byte, kRememberedBlob> blob{};
    if (path.size() >= blob.size())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    std::ranges::copy(infra::text_bytes(path), blob.begin());
    return card_.replace_file(
        svc::card_rel({svc::kConfigDir, remembered_blob_name(stem, row)}),
        blob
    );
}

}
