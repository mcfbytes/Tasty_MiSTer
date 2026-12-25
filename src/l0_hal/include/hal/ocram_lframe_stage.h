// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/ocram_lane_arg.h"
#include "hal/ocram_record.h"
#include "hal/ocram_types.h"
#include "hal/types.h"
#include "infra/seat.h"

namespace mister::hal::ocram {

template <Words kCapacity>
class LFrameStage {
    TASTY_SEAT_EXEMPT(component);
    static_assert(kCapacity > Words{});

public:
    void open(LinkWord opcode) noexcept {
        full_ = Words{};
        low_.reset();
        (void)push(opcode);
    }

    [[nodiscard]] bool push(LinkWord w) noexcept {
        if (full_ == kCapacity)
            return false;
        if (low_) {
            pack_(std::array{*low_, w});
            full_ = full_ + Words{1};
            low_.reset();
            return true;
        }

        pack_(std::array{w});
        low_ = w;
        return true;
    }

    [[nodiscard]] Words words() const noexcept { return low_ ? full_ + Words{1} : full_; }

    [[nodiscard]] RecordHeader header(LaneArg::Sel sel) const noexcept {
        return RecordHeader::lframe(LaneArg::of(sel, low_.has_value()), words());
    }

    [[nodiscard]] RecordHeader header(LaneArg::Sel sel, LaneArg::Tag tag) const noexcept {
        return RecordHeader::lframe(LaneArg::of(sel, low_.has_value()).capturing(tag), words());
    }

    [[nodiscard]] std::span<const std::uint32_t> payload() const noexcept {
        return words().prefix_of(std::span<const std::uint32_t>(ring_));
    }

private:
    template <std::size_t N>
    void pack_(const std::array<LinkWord, N>& link) noexcept {
        RecordHeader::pack_lframe(link, full_.past_in(std::span<std::uint32_t>{ring_}).first(1));
    }

    std::array<std::uint32_t, kCapacity.size()> ring_{};
    Words full_{};
    std::optional<LinkWord> low_{};
};

}
