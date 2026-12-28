// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "cores/file_tx.h"
#include "cores/stream_load.h"
#include "cores/stream_tx_record.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/session_params.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::cores {

struct MountedPath;

class StreamLoadHost final : public IStreamLoad {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::size_t kChunkBytes = kFileTxChunkBytes;
    static constexpr proto::BlockSize kChunk{kChunkBytes};

    [[nodiscard]] Ex<proto::SessionParams> stream_opening(const StreamAsk& ask) override;
    void stream_closed(proto::link::Wire& wire, const StreamLoadEnd& end) noexcept override;

    [[nodiscard]] Ex<void> mount(IoIndex slot, const MountedPath& p);

    [[nodiscard]] proto::FileSize bytes() const noexcept { return tx_.bytes(); }

    [[nodiscard]] svc::Crc32 crc() const noexcept { return tx_.crc(); }

    [[nodiscard]] infra::Tally transfers() const noexcept { return transfers_; }

    [[nodiscard]] proto::BlockCount chunks() const noexcept { return chunks_; }

    [[nodiscard]] infra::Tally mount_refusals() const noexcept { return mount_refusals_; }

    [[nodiscard]] proto::FioIndexByte last_index() const noexcept { return last_index_; }

private:
    StreamTxRecord tx_;
    infra::Tally transfers_{};
    proto::BlockCount chunks_{};
    infra::Tally mount_refusals_{};
    proto::FioIndexByte last_index_{};
};

[[nodiscard]] inline proto::FileSize tx_bytes_of(const StreamLoadHost& host) noexcept {
    return host.bytes();
}

[[nodiscard]] inline svc::Crc32 tx_crc_of(const StreamLoadHost& host) noexcept {
    return host.crc();
}

}
