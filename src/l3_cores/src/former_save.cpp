// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/former_save.h"

#include <cstddef>
#include <span>
#include <utility>

#include "infra/prelude.h"
#include "proto/types.h"
#include "svc/card_writer.h"
#include "svc/file.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::cores {

namespace {

constexpr proto::FileSize kCopyCap{16u * 1024u * 1024u};

[[nodiscard]] bool copied(const SavePlaces& at, const svc::Vfs& vfs, svc::CardWriter& card) {
    auto file = vfs.open(at.former, svc::OpenMode::ReadWhole);
    if (!file)
        return false;
    const auto size = (*file)->size();
    if (!size || *size > kCopyCap)
        return false;
    const auto bytes = svc::read_bounded(**file, kCopyCap);
    if (!bytes || proto::FileSize::of(std::span<const std::byte>(*bytes)) != *size)
        return false;
    return card.replace_file(at.stock, *bytes).has_value();
}

}

std::string save_to_mount(SavePlaces at, const svc::Vfs& vfs, svc::CardWriter& card) {
    const bool second_look = !at.former.empty()
        && !vfs.probe().file_exists(at.stock)
        && vfs.probe().file_exists(at.former);
    if (second_look && !copied(at, vfs, card))
        return std::move(at.former);
    return std::move(at.stock);
}

}
