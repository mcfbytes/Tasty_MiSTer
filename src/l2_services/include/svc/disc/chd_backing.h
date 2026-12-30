// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "svc/disc/chd_meta_row.h"
#include "svc/disc/chd_prefetch.h"
#include "svc/disc/chd_source.h"
#include "svc/disc/chd_unit.h"
#include "svc/disc/disc_backing.h"
#include "svc/disc/disc_counters.h"
#include "svc/disc/track.h"
#include "svc/vfs.h"

namespace mister::svc::disc {

struct ChdHandles {
    std::unique_ptr<IChdSource> primary{};
    std::unique_ptr<IChdSource> prefetch{};
};

class ChdBacking final : public IDiscBacking {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit ChdBacking(infra::OptRef<ChdPrefetch> prefetch = {}) noexcept : prefetch_(prefetch) {}

    [[nodiscard]] bool attached() const noexcept { return chd_ != nullptr; }

    [[nodiscard]] Ex<void> attach(ChdHandles handles);

    [[nodiscard]] std::optional<ChdMetaRow> track_metadata(TrackIndex index) {
        return chd_->track_metadata(index);
    }

    [[nodiscard]] Ex<std::span<std::byte>> read_subcode(
        proto::Lba lba,
        const Track& t,
        std::span<std::byte> dst
    );

    [[nodiscard]] bool prefetch_off() const noexcept { return !chd_ || geo_.hunk_bytes.empty(); }

    void advise_first_window(IFile& primary) noexcept;

    void park() noexcept {
        if (prefetch_ && !prefetch_->settle_park())
            park_timeouts_.add();
    }

    void release() noexcept;

    [[nodiscard]] std::uint32_t hunk_bytes() const noexcept { return geometry().hunk_detail(); }

    [[nodiscard]] ChdGeometry geometry() const noexcept {
        return chd_ != nullptr ? geo_ : ChdGeometry{};
    }

    [[nodiscard]] DiscCounters counters() const noexcept {
        return DiscCounters{
            .sync_decompress = sync_decompress_,
            .park_timeouts = park_timeouts_,
            .prefetch_refusals = prefetch_refusals_
        };
    }

    [[nodiscard]] infra::Tally sync_decompress() const noexcept { return sync_decompress_; }

    [[nodiscard]] infra::Tally park_timeouts() const noexcept { return park_timeouts_; }

    [[nodiscard]] infra::Tally prefetch_refusals() const noexcept { return prefetch_refusals_; }

private:
    [[nodiscard]] Ex<void> do_read_payload(
        proto::Lba lba,
        const Track& t,
        std::uint32_t s_off,
        std::span<std::byte> out
    ) override;

    [[nodiscard]] Ex<void> copy_from_(
        ChdUnit pos,
        infra::ByteCount into_frame,
        std::span<std::byte> out
    );

    std::unique_ptr<IChdSource> chd_;
    std::unique_ptr<std::byte[]> hunk_buf_;

    ChdGeometry geo_{};
    HunkIndex hunk_memo_{HunkIndex::none()};

    infra::OptRef<ChdPrefetch> prefetch_{};

    HunkCount prefetch_depth_{};
    infra::Tally sync_decompress_{};

    infra::Tally park_timeouts_{};
    infra::Tally prefetch_refusals_{};
};

}
