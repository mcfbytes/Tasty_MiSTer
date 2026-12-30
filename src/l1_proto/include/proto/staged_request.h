// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/byte_count.h"
#include "infra/tally.h"
#include "proto/block_geometry.h"
#include "proto/types.h"

namespace mister::proto {

struct StagedRequest {
    BlockSize block_size{};
    BlockCount count{};
    infra::Tally clamps{};

    [[nodiscard]] static constexpr StagedRequest of(BlockSize size, BlockCount count) noexcept {
        StagedRequest staged{.block_size = size, .count = count};
        if (staged.block_size > BlockSize{kBlockStagingBytes}) {
            staged.clamps.add();
            staged.block_size = BlockSize{kBlockStagingBytes};
        }
        const BlockCount most = staged.block_size.blocks_in(FileSize{kBlockStagingBytes});
        if (!staged.block_size.empty() && count > most) {
            staged.clamps.add();
            staged.count = most == BlockCount{} ? BlockCount{1} : most;
        }
        return staged;
    }

    [[nodiscard]] constexpr infra::ByteCount bytes() const noexcept {
        return block_size.window_count(count);
    }

    friend constexpr bool operator==(const StagedRequest&, const StagedRequest&) = default;
};

static_assert(
    StagedRequest::of(BlockSize{512}, BlockCount{64})
    == StagedRequest{BlockSize{512}, BlockCount{32}, infra::Tally{1}}
);
static_assert(
    StagedRequest::of(BlockSize{2 * kBlockStagingBytes}, BlockCount{2})
    == StagedRequest{BlockSize{kBlockStagingBytes}, BlockCount{1}, infra::Tally{2}}
);
static_assert(
    StagedRequest::of(BlockSize{0}, BlockCount{4})
    == StagedRequest{BlockSize{0}, BlockCount{4}, infra::Tally{}}
);
static_assert(
    StagedRequest::of(BlockSize{512}, BlockCount{32}).bytes().size() == kBlockStagingBytes
);

}
