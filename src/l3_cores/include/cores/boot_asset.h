// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "cores/asset_sweep.h"
#include "cores/host_bit_row.h"
#include "cores/types.h"
#include "infra/ascii.h"

namespace mister::cores {

enum class AssetAnchor : std::uint8_t {
    CoreHome,
    ImageDir,
    ImageParentDir,
};

enum class AssetWait : std::uint8_t { Ready, Miss, Pending };

enum class BootGroup : std::uint8_t {
    First,
    Second,
    Third,
};

struct BootAsset {
    std::string_view name;
    bool optional = true;
    AssetAnchor anchor = AssetAnchor::CoreHome;
    std::string_view subdir{};
    WideIoIndex dest{};
    BootGroup group = BootGroup::First;
    bool group_required = false;

    std::optional<FileSize> exact_size{};

    std::optional<HostFact> unless{};

    AssetSweep sweep = AssetSweep::None;

    std::span<const std::string_view> dropped_by_exts{};

    [[nodiscard]] constexpr bool accepts(FileSize size) const noexcept {
        return !exact_size || *exact_size == size;
    }

    [[nodiscard]] constexpr bool dropped_by(std::string_view ext) const noexcept {
        for (const std::string_view mine : dropped_by_exts)
            if (infra::ieq(mine, ext))
                return true;
        return false;
    }
};

inline constexpr std::size_t kMaxBootBuffers = 3;

inline constexpr std::size_t kMaxStartAssets = 5;

consteval std::array<BootAsset, 5> stock_start_chain() {
    const auto row = [](std::string_view name, std::uint8_t sub) consteval {
        return BootAsset{.name = name, .dest = WideIoIndex::of(IoIndex{}, sub)};
    };
    return {
        {row("boot0.rom", 0),
         row("boot1.rom", 1),
         row("boot2.rom", 2),
         row("boot3.rom", 3),
         row("boot.rom", 0)}
    };
}

inline constexpr auto kCoreHomeChain = stock_start_chain();
static_assert(kCoreHomeChain.size() <= kMaxStartAssets);

static_assert(
    kCoreHomeChain[1].dest == WideIoIndex{0x40}
    && kCoreHomeChain[2].dest == WideIoIndex{0x80}
    && kCoreHomeChain[3].dest == WideIoIndex{0xC0}
);

[[nodiscard]] constexpr bool start_row_sends(const BootAsset& row, bool index0_taken) noexcept {
    return !(index0_taken && row.dest == WideIoIndex{});
}

}
