// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "boards/agilex5/agilex5_pair_stat.h"
#include "hal/block_view.h"
#include "hal/board_link.h"
#include "hal/board_profile.h"
#include "hal/posted_pair.h"
#include "hal/gpo_gpi_port.h"
#include "hal/link_timing.h"
#include "hal/ocram_run.h"
#include "hal/reach_lend.h"
#include "hal/reg_block.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::infra::xthread {
struct RtStats;
}

namespace mister::boards::agilex5 {

class GatedPairLink final : public hal::IBoardLink, public hal::IOcramRun {
    TASTY_SEAT_RESIDENT(RT);

public:
    [[nodiscard]] static std::optional<GatedPairLink> over(
        const hal::BoardProfile& row,
        const hal::LinkTimingValues& timing,
        xthread::RtStats* stats = nullptr
    ) noexcept;
    ~GatedPairLink() override = default;
    GatedPairLink(GatedPairLink&&) noexcept = default;
    GatedPairLink& operator=(GatedPairLink&&) noexcept = default;

    [[nodiscard]] bool ready() const override;
    [[nodiscard]] hal::LinkStanding standing() const noexcept override;
    void quiesce() noexcept override;
    [[nodiscard]] Ex<void> rearm(hal::ReachLend lend) override;

    [[nodiscard]] Ex<hal::CoreTypeByte> identify() override;
    hal::CoreCapabilities latch_capabilities() override;
    void set_core_reset(bool asserted) override;
    void clear_signals() override;

    void select(hal::ChipSelect cs) override;
    void deselect() override;
    [[nodiscard]] Ex<hal::LinkWord> transfer(hal::LinkWord out) override;
    [[nodiscard]] hal::Width width() const noexcept override;
    [[nodiscard]] hal::IoVersion io_version() const noexcept override;
    [[nodiscard]] Ex<void> block_write(std::span<const std::uint8_t> data) override;
    [[nodiscard]] Ex<void> block_read(std::span<std::uint8_t> data) override;
    [[nodiscard]] Ex<void> post(hal::LinkWord out) override;
    [[nodiscard]] Ex<bool> posted_done() override;
    void abandon_post() noexcept override;
    [[nodiscard]] Ex<bool> transfer_or_post(hal::LinkWord out) override;
    [[nodiscard]] bool posted() const noexcept override;

    [[nodiscard]] hal::PinSample sample() const noexcept override;
    void ocram_run(hal::OcramRunEdge edge) override;

private:
    friend struct GatedPairLinkTestAccess;
    GatedPairLink(hal::GpoGpiPort port, hal::PostedPair pair) noexcept;

    [[nodiscard]] Ex<void> refuse_unless_live_() const noexcept;

    hal::GpoGpiPort port_;
    hal::PostedPair pair_;
    hal::BlockView<PairStatBlock> stat_;
    bool armed_ = false;
    std::optional<hal::RegWord> overflow_;
};

}
