// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/words_block_decl.h"

#include <cstddef>

#include "hal/words_block.h"
#include "infra/prelude.h"
#include "kinded_dir_entry.h"

namespace mister::proto::link {

namespace {

enum class WordsWord : std::size_t { None = 0 };

constexpr DirEntryFacts kFacts{
    DirEntryKind::Words,
    kKnownMajor(DirEntryKind::Words),
    hal::LwExtent::of_layout<hal::WordsBlock>()
};

}

[[nodiscard]] Ex<WordsBlockDecl> find_words_block(
    const SysDirectoryImage& dir,
    hal::LwExtent window
) noexcept {
    auto e = find_kinded<WordsWord>(dir, kFacts, window);
    if (!e)
        return std::unexpected(e.error());
    return WordsBlockDecl{.offset = e->offset(), .size = e->size(), .index = e->index()};
}

static_assert(!CarriesOpBitmap<WordsWord>, "a WORDS entry declares no ops bitmap");

}
