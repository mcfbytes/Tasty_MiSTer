// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "hal/aperture_node_decl.h"
#include "hal/fabric_region.h"
#include "hal/fpga_aperture.h"
#include "hal/fpga_memory.h"
#include "hal/hps_ddr_region.h"
#include "infra/byte_offset.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/nic_slot_word.h"
#include "svc/nic_window.h"
#include "svc/nic_window_source.h"

namespace mister::svc {

class NicMappedWindow final : public INicWindowSource, private INicWindow {
    TASTY_SEAT_RESIDENT(Nic);

public:
    NicMappedWindow(
        const hal::HpsDdrRegion& page,
        const hal::FpgaAperture& aperture,
        const hal::ApertureNodeDecl& node
    ) noexcept
        : page_(page),
          aperture_(aperture),
          node_(node) {}

    NicMappedWindow(const NicMappedWindow&) = delete;
    NicMappedWindow& operator=(const NicMappedWindow&) = delete;

    [[nodiscard]] Ex<void> open(infra::OptRef<const hal::FabricRegion> at) override;
    [[nodiscard]] INicWindow& window() noexcept override;
    void close() noexcept override;

private:
    [[nodiscard]] std::byte load(infra::ByteOffset at) const noexcept override;
    void store(infra::ByteOffset at, std::byte b) noexcept override;
    [[nodiscard]] NicSlotWord load_slot(infra::ByteOffset at) const noexcept override;
    void store_slot(infra::ByteOffset at, NicSlotWord w) noexcept override;
    void copy_out(infra::ByteOffset at, std::span<std::byte> dst) const noexcept override;
    void copy_in(infra::ByteOffset at, std::span<const std::byte> src) noexcept override;

    [[nodiscard]] Ex<hal::FpgaMemory> map_(infra::OptRef<const hal::FabricRegion> at) const;

    hal::HpsDdrRegion page_;
    hal::FpgaAperture aperture_;
    hal::ApertureNodeDecl node_;
    std::optional<hal::FpgaMemory> mapped_;
};

}
