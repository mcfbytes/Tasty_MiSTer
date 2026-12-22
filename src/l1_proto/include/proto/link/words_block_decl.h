// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/sys_directory.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/link/sys_directory_image.h"

namespace mister::proto::link {

struct WordsBlockDecl {
    hal::LwOffset offset{};
    hal::LwExtent size{};
    hal::SysDirectory::EntryIndex index{};
};

[[nodiscard]] Ex<WordsBlockDecl> find_words_block(
    const SysDirectoryImage& dir,
    hal::LwExtent window
) noexcept;

}
