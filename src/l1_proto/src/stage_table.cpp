// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/stage_table.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "infra/endian.h"

namespace mister::proto {

namespace {

struct TableWord {
    static constexpr infra::ByteCount kBytes{4};
    static const TableWord kMagic;
    std::uint32_t v = 0;

    [[nodiscard]] static TableWord of(StageSeq seq) noexcept { return TableWord{seq.v}; }

    [[nodiscard]] static TableWord of(StageDest dest) noexcept { return TableWord{dest.v}; }

    [[nodiscard]] static TableWord of(os::FileSize bytes) noexcept {
        return TableWord{bytes.low_word()};
    }

    [[nodiscard]] static TableWord of(StageTable::EntryCount count) noexcept {
        return TableWord{count.v};
    }

    [[nodiscard]] std::array<std::byte, kBytes.size()> stored() const noexcept {
        std::array<std::byte, kBytes.size()> le{};
        infra::store_le<std::uint32_t>(std::span{le}, v);
        return le;
    }
};

constexpr TableWord TableWord::kMagic{0x3147'5453u};

[[nodiscard]] std::vector<std::byte> stored(std::span<const TableWord> words) {
    std::vector<std::byte> out;
    out.reserve(words.size() * TableWord::kBytes.size());
    for (const TableWord w : words) {
        const auto le = w.stored();
        out.insert(out.end(), le.begin(), le.end());
    }
    return out;
}

}

Ex<StageTable::Layout> StageTable::plan(
    std::span<const StageWrite> writes,
    os::FileSize extent
) noexcept {
    const std::optional<EntryCount> count = EntryCount::of(writes);
    if (!count)
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), 0});
    const os::FileSize table = count->table_bytes();
    if (table > extent)
        return std::unexpected(table.refusal(Errc::slot_range, ERR_SITE()));
    os::FileSize total = table;
    for (const StageWrite& w : writes) {
        if (w.len.empty())
            return std::unexpected(w.len.refusal(Errc::bad_format, ERR_SITE()));
        if (!w.lands())
            return std::unexpected(w.len.refusal(Errc::slot_range, ERR_SITE()));
        total = total.advance(w.len);
    }
    if (total > extent)
        return std::unexpected(total.refusal(Errc::slot_range, ERR_SITE()));
    return Layout{.table = table, .total = total};
}

std::vector<StageEntry> StageTable::entries(std::span<const StageWrite> writes) {
    std::vector<StageEntry> out;
    out.reserve(writes.size());
    os::FileSize at = EntryCount::of(writes).value_or(EntryCount{}).table_bytes();
    for (const StageWrite& w : writes) {
        out.push_back(StageEntry{.dest = w.dest, .src = at, .len = w.len});
        at = at.advance(w.len);
    }
    return out;
}

std::vector<std::byte> StageTable::encode_entries(std::span<const StageEntry> entries) {
    std::vector<TableWord> words;
    words.reserve(entries.size() * (kEntryBytes / TableWord::kBytes));
    for (const StageEntry& e : entries) {
        words.insert(
            words.end(),
            {TableWord::of(e.dest), TableWord::of(e.src), TableWord::of(e.len), TableWord{}}
        );
    }
    return stored(words);
}

StageTable::Header StageTable::encode_header(StageSeq seq, std::span<const StageEntry> entries) {
    const EntryCount count = EntryCount::of(entries).value_or(EntryCount{});
    const std::array
        words{TableWord::kMagic, TableWord::of(seq), TableWord::of(count), TableWord{}};
    Header h{};
    std::ranges::copy(stored(words), h.begin());
    return h;
}

}
