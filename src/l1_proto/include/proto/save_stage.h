// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

#include "infra/message_sum.h"
#include "infra/seat.h"
#include "proto/autosave_policy.h"
#include "proto/in_place_opens.h"
#include "proto/save_stage_report.h"
#include "proto/save_stage_row.h"
#include "proto/save_stage_types.h"
#include "proto/stage_key.h"

namespace mister::proto {

enum class SaveBackup : std::uint64_t { None, SessionStart };

enum class SavePass : std::uint64_t { User, Unasked };

struct SaveStageOrder {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint64_t { Commit, CommitAll, Doubt, KeepCopies, kCount };

    struct Commit {
        static constexpr Kind kKind = Kind::Commit;
        StageKey key{};
        StageRevision rev{};
        SaveBackup backup = SaveBackup::None;
        SavePass pass = SavePass::User;
    };

    struct CommitAll {
        static constexpr Kind kKind = Kind::CommitAll;
        CommitAllSeq seq{};
    };

    struct Doubt {
        static constexpr Kind kKind = Kind::Doubt;
        StageKey key{};
    };

    struct KeepCopies {
        static constexpr Kind kKind = Kind::KeepCopies;
        SaveCopyCount count{};
    };

    static constexpr std::size_t kStore = sizeof(Commit);
    static_assert(
        sizeof(Commit) >= sizeof(CommitAll)
            && sizeof(Commit) >= sizeof(Doubt)
            && sizeof(Commit) >= sizeof(KeepCopies),
        "the store holds every alternative"
    );

    using Alternatives = std::tuple<Commit, CommitAll, Doubt, KeepCopies>;

    Kind kind = Kind::Commit;
    alignas(alignof(Commit)) std::array<std::byte, kStore> store{};
};

static_assert(infra::MessageSum<SaveStageOrder> && infra::alternatives_are_total<SaveStageOrder>());

}
