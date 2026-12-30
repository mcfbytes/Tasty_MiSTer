// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/seat.h"
#include "hal/boards_table.h"
#include "hal/boot_handoff.h"
#include "hal/fpga_memory.h"
#include "infra/prelude.h"
#include "hal/phys_region.h"
#include "os/types.h"

namespace mister::boards::cyclone_v {

inline constexpr hal::HpsDdrRegion kHandoffPage = hal::HpsDdrRegion::below(
    hal::board_by_id(hal::BoardId::De10Nano).fpga_mem,
    hal::PhysRegion{os::PhysAddr{0x1FFF'F000u}, 0x1000u, "uboot-handoff"}
);

inline constexpr auto kHandoffEnvCookie = std::to_array<std::uint8_t>({0x21, 0x43, 0x65, 0x87});
inline constexpr auto kHandoffSdramCookie = std::to_array<std::uint8_t>({0x12, 0x57});
inline constexpr auto kHandoffAltCfgCookie = std::to_array<std::uint8_t>({0x34, 0x99, 0xBA});

inline constexpr std::uint32_t kHandoffRebootWarm = hal::RebootFlag::kWarm;
inline constexpr std::size_t kHandoffEnvOffset = 0;
inline constexpr std::size_t kHandoffSdramOffset = 0xF00;
inline constexpr std::size_t kHandoffAltCfgOffset = 0xF04;
inline constexpr std::size_t kHandoffRebootOffset = 0xF08;

inline constexpr std::size_t kCellBytes = 4;

struct HandoffCell {
    std::size_t at;
    std::span<const std::uint8_t> cookie;

    [[nodiscard]] constexpr bool present(
        std::span<const std::uint8_t, kCellBytes> cell
    ) const noexcept {
        return std::ranges::equal(cookie, cell.first(cookie.size()));
    }

    [[nodiscard]] constexpr std::span<const std::uint8_t> value_of(
        std::span<const std::uint8_t, kCellBytes> cell
    ) const noexcept {
        return cell.subspan(cookie.size());
    }

    [[nodiscard]] std::span<const std::byte> cookie_bytes() const noexcept {
        return std::as_bytes(cookie);
    }
};

inline constexpr HandoffCell kEnvCell{kHandoffEnvOffset, kHandoffEnvCookie};
inline constexpr HandoffCell kSdramCell{kHandoffSdramOffset, kHandoffSdramCookie};
inline constexpr HandoffCell kAltCfgCell{kHandoffAltCfgOffset, kHandoffAltCfgCookie};
static_assert(
    kEnvCell.cookie.size() <= kCellBytes
    && kSdramCell.cookie.size() <= kCellBytes
    && kAltCfgCell.cookie.size() <= kCellBytes
);

inline constexpr std::array<char, 2> kEnvTrailer{'"', '\n'};

inline constexpr std::size_t kHandoffEnvLimit = kHandoffSdramOffset;

inline constexpr std::uint16_t kHandoffSdramPresent = hal::SdramCfg::kCookiePresent;

class UbootHandoffPage final : public hal::IBootHandoff {
    TASTY_SEAT_RESIDENT(Main);

public:
    [[nodiscard]] static Ex<UbootHandoffPage> open();

    explicit UbootHandoffPage(hal::FpgaMemory page) noexcept : page_(std::move(page)) {}

    [[nodiscard]] Ex<hal::HandoffPage> handoff() override;

    [[nodiscard]] Ex<void> write_env(
        std::string_view core_name,
        std::span<const std::byte> cfg
    ) override;

    [[nodiscard]] Ex<void> write_sdram_cfg(hal::SdramCfg cfg) override;

    [[nodiscard]] Ex<void> write_altcfg(std::uint8_t alt) override;

    [[nodiscard]] Ex<void> write_reboot_flag(bool warm) override;

private:
    using CellBytes = std::array<std::uint8_t, kCellBytes>;
    [[nodiscard]] Ex<CellBytes> read_cell_(const HandoffCell& cell) const;

    [[nodiscard]] Ex<void> write_cell_(const HandoffCell& cell, std::span<const std::byte> value);

    hal::FpgaMemory page_;
};

}
