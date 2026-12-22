// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/types.h"
#include "proto/stage_dest.h"
#include "proto/stage_seq.h"
#include "proto/stage_write.h"

namespace mister::proto {

struct StageEntry {
    StageDest dest{};
    os::FileSize src{};
    os::FileSize len{};

    [[nodiscard]] constexpr bool lands() const noexcept { return dest.lands(len); }

    [[nodiscard]] constexpr bool lies_in(os::FileSize extent) const noexcept {
        return src <= extent && len <= extent - src;
    }

    friend constexpr bool operator==(StageEntry, StageEntry) = default;
};

class StageTable {
public:
    static constexpr infra::ByteCount kHeaderBytes{16};
    static constexpr infra::ByteCount kEntryBytes{16};
    using Header = std::array<std::byte, kHeaderBytes.size()>;

    struct EntryCount {
        static const EntryCount kMost;
        std::uint32_t v = 0;

        template <class Row>
        [[nodiscard]] static constexpr std::optional<EntryCount> of(
            std::span<const Row> rows
        ) noexcept {
            if (rows.empty() || rows.size() > kMost.v)
                return std::nullopt;
            return EntryCount{static_cast<std::uint32_t>(rows.size())};
        }

        [[nodiscard]] constexpr os::FileSize table_bytes() const noexcept {
            return os::FileSize::of(kHeaderBytes + kEntryBytes * std::size_t{v});
        }

        friend constexpr bool operator==(EntryCount, EntryCount) = default;
        friend constexpr auto operator<=>(EntryCount, EntryCount) = default;
    };

    struct Layout {
        os::FileSize table{};
        os::FileSize total{};
    };

    struct Decoded {
        StageStatus status = StageStatus::BadTable;
        StageSeq seq{};
        std::vector<StageEntry> entries{};
    };

    [[nodiscard]] static Ex<Layout> plan(
        std::span<const StageWrite> writes,
        os::FileSize extent
    ) noexcept;

    [[nodiscard]] static std::vector<StageEntry> entries(std::span<const StageWrite> writes);
    [[nodiscard]] static std::vector<std::byte> encode_entries(std::span<const StageEntry> entries);

    [[nodiscard]] static Header encode_header(StageSeq seq, std::span<const StageEntry> entries);

    [[nodiscard]] static Decoded decode(std::span<const std::byte> extent);
};

inline constexpr StageTable::EntryCount StageTable::EntryCount::kMost{4096};

}
