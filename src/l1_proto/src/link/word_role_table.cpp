// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/word_role_table.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/reg_field.h"
#include "hal/word_cell.h"
#include "hal/words_block.h"
#include "infra/affine.h"
#include "infra/listed_enum.h"
#include "infra/prelude.h"
#include "proto/disk_protocol.h"

namespace mister::proto::link {

namespace {

constexpr std::array kUses{
    WordUse::DiskRequest,
    WordUse::DiskFifo,
    WordUse::DiskStanding,
    WordUse::StageDoorbell,
    WordUse::StageDone,
    WordUse::StageBase,
    WordUse::StageSize
};

struct Descriptor {
    static constexpr hal::RegField<std::uint32_t> kUse{0, 0xFFFF};
    static constexpr hal::RegField<std::uint32_t> kProtocol{16, 0xFF};
    static constexpr hal::RegField<std::uint32_t> kStored{24, 0x1};
    static constexpr hal::RegField<std::uint32_t> kReserved{25, 0x7F};
    std::uint32_t v = 0;

    [[nodiscard]] static Descriptor of(hal::RegWord w) noexcept { return Descriptor{w.bits()}; }

    [[nodiscard]] std::optional<WordRole> role() const noexcept {
        const std::optional<WordUse> use = infra::listed_enum_of(kUses, kUse.get(v));

        const DiskProtocol protocol{static_cast<std::uint8_t>(kProtocol.get(v))};
        if (!use || !protocol.listed() || kReserved.test(v))
            return std::nullopt;
        return WordRole{*use, protocol};
    }

    [[nodiscard]] WordDir dir() const noexcept {
        return kStored.test(v) ? WordDir::Write : WordDir::Read;
    }
};

}

Ex<WordRoleTable> WordRoleTable::decode(std::span<const hal::RegWord> words) noexcept {
    using hal::WordRoleIndex;
    if (words.empty())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    const std::optional<hal::WordRoleCount> listed = hal::WordRoleCount::of(words.front());
    if (!listed || !listed->table_in(words)) {
        return std::unexpected(words.front().refusal(Errc::bad_format, ERR_SITE()));
    }
    const WordRoleIndex end = infra::affine::end_of<WordRoleIndex>(*listed);
    WordRoleTable out;
    for (WordRoleIndex i{}; i < end; i += hal::WordRoleCount{1}) {
        const auto entry = i.entry_in(words);
        const hal::RegWord descriptor = entry.front();
        const hal::RegWord offset = entry.back();
        const std::optional<WordRole> role = Descriptor::of(descriptor).role();
        if (!role)
            continue;
        const hal::LwOffset at = hal::LwOffset::of(offset);
        if (!at.dword_aligned()
            || at < end.entry_at()
            || !at.fits(
                hal::LwExtent::of_layout<hal::WordsBlock>(),
                hal::LwExtent::of_layout<hal::WordCell>()
            )) {
            return std::unexpected(offset.refusal(Errc::bad_format, ERR_SITE()));
        }
        if (out.find(*role))
            return std::unexpected(descriptor.refusal(Errc::bad_format, ERR_SITE()));
        out.rows_[infra::affine::end_of<WordRoleIndex>(out.count_)] = WordRoleEntry{
            .role = *role,
            .dir = Descriptor::of(descriptor).dir(),
            .at = at
        };
        out.count_ += hal::WordRoleCount{1};
    }
    return out;
}

std::optional<hal::WordRoleIndex> WordRoleTable::find(WordRole role) const noexcept {
    for (hal::WordRoleIndex i{}; infra::affine::in_bounds(count_, i); i += hal::WordRoleCount{1})
        if (rows_[i].role == role)
            return i;
    return std::nullopt;
}

}
