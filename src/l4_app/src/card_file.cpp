// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/card_file.h"

#include "svc/file.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::app {

bool card_has_file(const svc::Vfs& files, std::string_view rel) {
    return files.probe().file_exists(rel);
}

infra::ByteCount read_card_file(
    const svc::Vfs& files,
    std::string_view rel,
    std::span<std::byte> into
) {
    const auto file = files.open(rel, svc::OpenMode::ReadWhole);
    if (!file)
        return {};
    return (*file)->read_prefix_at(proto::kFileStart, into).value_or(infra::ByteCount{});
}

}
