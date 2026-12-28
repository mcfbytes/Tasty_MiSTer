// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/types.h"
#include "app/cheat_apply.h"
#include "app/cheat_blob_cell.h"
#include "infra/prelude.h"
#include "app/tx_digest_cell.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/link/cheat_feed.h"

namespace mister::app {

class CheatLink final : public ICheatApply {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit CheatLink(const CheatBlobCell& blob) noexcept : blob_(blob) {}

    CheatLink(const CheatLink&) = delete;
    CheatLink& operator=(const CheatLink&) = delete;

    void content_loaded(
        proto::link::Wire& wire,
        cores::Core& core,
        const TxDigest& loaded
    ) noexcept override;
    [[nodiscard]] bool apply_cheats_counted(
        proto::link::Wire& wire,
        const CheatCall& call
    ) noexcept override;

    [[nodiscard]] bool feed_held() const noexcept {
        TASTY_SEAT_BODY(CheatLink);
        return feed_.held();
    }

    void resume_feed(proto::link::Wire& wire) noexcept override;
    void abandon_feed(proto::link::Wire& wire) noexcept override;

    [[nodiscard]] const TxDigestCell& tx_digest_cell() const noexcept { return digest_cell_; }

    [[nodiscard]] infra::Tally applies() const noexcept { return applies_; }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

    [[nodiscard]] infra::Tally feed_holds() const noexcept { return feed_holds_; }

private:
    const xthread::Telemetry<CheatBlob, SeatTag::Ui>& blob_;

    TxDigest digest_scratch_{};
    TxDigestCell digest_cell_{};
    CheatBlobCell::Reader blob_reader_{};
    CheatBlob blob_scratch_{};

    proto::link::CheatFeed feed_{};
    infra::Tally applies_{};
    infra::Tally refusals_{};
    infra::Tally feed_holds_{};
};

}
