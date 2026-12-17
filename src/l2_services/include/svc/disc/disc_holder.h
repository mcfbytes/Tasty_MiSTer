// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/disc/chd_prefetch.h"
#include "svc/disc/cue_policy.h"
#include "svc/disc/disc_ask.h"
#include "svc/disc/disc_engine.h"
#include "svc/disc/sector_header.h"
#include "svc/image_opener.h"
#include "svc/vfs.h"

namespace mister::svc::disc {

class DiscHolder final {
    TASTY_SEAT_RESIDENT(Io);

public:
    DiscHolder() : prefetch_(own_.emplace()) {}

    explicit DiscHolder(std::span<const DiscForm> refused)
        : prefetch_(own_.emplace()),
          refused_(refused) {}

    explicit DiscHolder(ChdPrefetch& prefetch) noexcept : prefetch_(prefetch) {}

    DiscHolder(const DiscHolder&) = delete;
    DiscHolder& operator=(const DiscHolder&) = delete;
    DiscHolder(DiscHolder&&) = delete;
    DiscHolder& operator=(DiscHolder&&) = delete;

    [[nodiscard]] Ex<void> create(const IImageOpener& opener, CuePolicy policy) {
        engine_.reset();
        return adopt_(DiscEngine::create(opener, policy, prefetch_));
    }

    [[nodiscard]] Ex<void> create(const Vfs& vfs, CuePolicy policy) {
        engine_.reset();
        return adopt_(DiscEngine::create(vfs, policy, prefetch_));
    }

    void reset() noexcept { engine_.reset(); }

    [[nodiscard]] infra::OptRef<DiscEngine> engine() noexcept {
        return engine_ ? infra::OptRef<DiscEngine>{*engine_} : infra::OptRef<DiscEngine>{};
    }

    [[nodiscard]] infra::OptRef<const DiscEngine> engine() const noexcept {
        return engine_ ? infra::OptRef<const DiscEngine>{*engine_}
                       : infra::OptRef<const DiscEngine>{};
    }

    [[nodiscard]] Ex<std::span<std::byte>> read_form(
        DiscForm form,
        proto::Lba lba,
        std::span<std::byte> dst,
        std::optional<SectorHeader> header = {}
    ) {
        if (!engine_)
            return std::unexpected(Error{Errc::mount_failed, ERR_SITE(), 0});
        if (std::ranges::find(refused_, form) != refused_.end()) {
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
        }
        DiscEngine& engine = *engine_;
        switch (form) {
            case DiscForm::UserData:
                return engine.read_user_data(lba, dst);
            case DiscForm::RawFrame:

                return engine.read_raw_frame(lba, dst, header);
            case DiscForm::Subcode:
                return engine.read_subcode(lba, dst);
            case DiscForm::FullFrame:
                return engine.read_full_frame(lba, dst);
        }
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

private:
    [[nodiscard]] Ex<void> adopt_(Ex<DiscEngine> built) {
        if (!built)
            return std::unexpected(built.error());
        engine_.emplace(std::move(*built));
        return {};
    }

    std::optional<ChdPrefetch> own_;
    ChdPrefetch& prefetch_;
    std::span<const DiscForm> refused_{};
    std::optional<DiscEngine> engine_;
};

}
