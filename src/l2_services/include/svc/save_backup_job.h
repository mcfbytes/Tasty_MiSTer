// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/autosave_policy.h"
#include "proto/save_stage_types.h"
#include "proto/types.h"
#include "svc/copy_overlap.h"
#include "svc/file.h"
#include "svc/save_copy_no.h"

namespace mister::svc {

class CardWriter;
class Vfs;

class SaveBackupJob {
    TASTY_SEAT_RESIDENT(Io);

public:
    enum class Outcome : std::uint8_t { Working, Kept, Skipped };

    struct Desk {
        const Vfs& card;
        std::string_view save;
        std::string_view temp;
        std::span<std::byte> chunk;
    };

    explicit SaveBackupJob(proto::SaveCopyCount keep) noexcept
        : last_(SaveCopyNo::oldest_of(keep)) {}

    [[nodiscard]] Outcome step(const Desk& d, CardWriter& writer) noexcept;

    static constexpr std::string_view kSuffix = ".bak";

    static constexpr std::string_view kSpareHead = ".tasty-";
    static constexpr std::string_view kSpareTail = "~";

private:
    enum class Step : std::uint8_t { Survey, Match, Weigh, Reuse, Copy, Move, Clear };

    struct Pair {
        std::unique_ptr<IFile> older{};
        std::unique_ptr<IFile> newer{};
        proto::FileSize older_size{};
        proto::FileSize newer_size{};
        proto::FileOffset at{};
        CopyOverlap overlap{};

        [[nodiscard]] bool over() const noexcept { return at == proto::kFileStart + older_size; }
    };

    struct Stretch {
        std::span<const std::byte> older{};
        std::span<const std::byte> newer{};
    };

    [[nodiscard]] Outcome survey_(const Desk& d);
    [[nodiscard]] Outcome match_(const Desk& d);
    [[nodiscard]] Outcome weigh_(const Desk& d);
    [[nodiscard]] Outcome reuse_(const Desk& d, CardWriter& writer);
    [[nodiscard]] Outcome copy_(const Desk& d, CardWriter& writer);
    [[nodiscard]] Outcome move_(const Desk& d, CardWriter& writer);
    [[nodiscard]] Outcome clear_(const Desk& d, CardWriter& writer);

    [[nodiscard]] Outcome copy_refused_(const Error& e) noexcept;

    [[nodiscard]] bool open_pair_(const Desk& d, SaveCopyNo older);

    [[nodiscard]] std::optional<Stretch> read_pair_(const Desk& d);
    void take_room_(SaveCopyNo no) noexcept;

    Step step_ = Step::Survey;
    SaveCopyNo at_ = kNewestSaveCopy;
    SaveCopyNo last_;
    bool only_repeats_ = false;
    bool full_ = false;
    std::optional<SaveCopyNo> room_{};
    bool room_free_ = false;
    std::optional<Pair> pair_{};
    std::unique_ptr<IFile> from_{};
    std::unique_ptr<IFile> to_{};
    proto::FileSize size_{};
    proto::FileOffset cursor_{};
};

}
