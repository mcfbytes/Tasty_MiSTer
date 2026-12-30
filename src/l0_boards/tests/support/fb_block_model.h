// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>

#include "boards/agilex5/agilex5_fb_scanout.h"
#include "hal/block_view.h"
#include "hal/reg_block.h"
#include "hal/reg_word.h"

namespace mister::testing {

class FbBlockModel {
public:
    using Layout = boards::agilex5::Layout;
    using Reg = Layout::Reg;
    static constexpr std::uint32_t kUntouched = 0x5A5A'5A5Au;

    FbBlockModel() noexcept {
        words_.fill(kUntouched);
        set(Reg::Magic, Layout::kMagic.bits());
        set(Reg::Version, 3u);
        set(Reg::Status, Layout::kStatusIdle.bits());
    }

    static_assert(!hal::RegWord{kUntouched}.intersects(Layout::kCtrlEnable));
    FbBlockModel(const FbBlockModel&) = delete;
    FbBlockModel& operator=(const FbBlockModel&) = delete;

    [[nodiscard]] hal::BlockView<Layout> view() noexcept {
        return *hal::reg::Block::over(std::span<std::uint32_t>(words_)).view<Layout>(0u);
    }

    [[nodiscard]] std::uint32_t at(Reg r) const noexcept { return words_[index(r)]; }

    void set(Reg r, std::uint32_t v) noexcept { words_[index(r)] = v; }

    void poll(std::chrono::microseconds) noexcept {
        if (frames_run)
            set(Reg::Status, at(Reg::Status) + kOneFrame);
        if ((at(Reg::Ctrl) & Layout::kCtrlEnable.bits()) != 0u) {
            saw_enabled = true;
            if (!frames_run)
                return;
            const bool black = at(Reg::Width) == Layout::kNoWidth.bits();
            set(Reg::Status,
                refuse_settings || black ? at(Reg::Status) & ~Layout::kStatusAccepted.bits()
                                         : at(Reg::Status) | Layout::kStatusAccepted.bits());
            if (!black || idle_needs_ctrl_off)
                return;
        } else if (frames_run) {
            set(Reg::Status, at(Reg::Status) & ~Layout::kStatusAccepted.bits());
        }
        if (never_idle)
            return;
        if (++polls_ >= polls_to_idle)
            set(Reg::Status, at(Reg::Status) | Layout::kStatusIdle.bits());
    }

    void reading() noexcept {
        set(Reg::Status, at(Reg::Status) & ~Layout::kStatusIdle.bits());
        polls_ = 0;
    }

    [[nodiscard]] bool untouched() const noexcept {
        for (const Reg r :
             {Reg::Ctrl, Reg::BaseLo, Reg::BaseHi, Reg::Width, Reg::Height, Reg::Stride}) {
            if (at(r) != kUntouched)
                return false;
        }
        return true;
    }

    unsigned polls_to_idle = 3;
    bool never_idle = false;
    bool refuse_settings = false;
    bool idle_needs_ctrl_off = false;
    bool frames_run = true;
    bool saw_enabled = false;

private:
    static constexpr std::uint32_t kOneFrame = 1u << 16;

    static constexpr std::size_t index(Reg r) noexcept {
        return static_cast<std::size_t>(r) / sizeof(std::uint32_t);
    }

    std::array<std::uint32_t, Layout::kSize / sizeof(std::uint32_t)> words_{};
    unsigned polls_ = 0;
};

}
