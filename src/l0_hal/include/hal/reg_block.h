// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

#include "infra/seat.h"
#include "hal/block_view.h"
#include "hal/phys_region.h"
#include "hal/reg_lend.h"
#include "hal/types.h"
#include "os/map_length.h"
#include "os/mmio_region.h"

namespace mister::hal::reg {

class Block {
    TASTY_SEAT_EXEMPT(component);

public:
    enum Align : std::uint32_t { kWordAlignMask = 3 };

    Block() = default;

    Block(Block&& o) noexcept
        : base_(std::exchange(o.base_, nullptr)),
          len_(std::exchange(o.len_, 0)) {}

    Block& operator=(Block&& o) noexcept {
        if (this != &o) {
            base_ = std::exchange(o.base_, nullptr);
            len_ = std::exchange(o.len_, 0);
        }
        return *this;
    }

    Block(const Block&) = delete;
    Block& operator=(const Block&) = delete;
    ~Block() = default;

    [[nodiscard]] static Lend lend_of(const os::MmioRegion& pages, os::MapLength lead) noexcept {
        const os::MapLength rest = pages.extent().less(lead).value_or(os::MapLength{});
        return Lend(rest.over(lead.into(static_cast<volatile std::byte*>(pages.base()))));
    }

    [[nodiscard]] static Block of(const os::MmioRegion& pages, std::size_t lead) noexcept {
        return redeem(lend_of(pages, os::MapLength{lead}));
    }

    [[nodiscard]] static Block of(const os::MmioRegion& pages, os::MapLength lead) noexcept {
        return redeem(lend_of(pages, lead));
    }

    [[nodiscard]] static Block over(std::span<std::uint32_t> words) noexcept {
        return redeem(Lend::over(words));
    }

    [[nodiscard]] static Block redeem(Lend l) noexcept { return Block(l.base_, l.len_); }

    [[nodiscard]] bool lent() const noexcept { return base_ != nullptr; }

    [[nodiscard]] std::size_t size() const noexcept { return len_; }

    [[nodiscard]] Block first(std::size_t n) && noexcept {
        const std::size_t len = n < len_ ? n : len_;
        len_ = 0;
        return Block(std::exchange(base_, nullptr), len);
    }

    [[nodiscard]] Block first(os::MapLength n) && noexcept {
        const std::size_t len = n.capped(len_);
        len_ = 0;
        return Block(std::exchange(base_, nullptr), len);
    }

    template <class Layout>
    [[nodiscard]] std::optional<BlockView<Layout>> view(std::uint32_t byte_off) const noexcept {
        const std::size_t off = byte_off;
        if (base_ == nullptr
            || (byte_off & kWordAlignMask) != 0u
            || !span_fits(off, Layout::kSize, len_)) {
            return std::nullopt;
        }
        return BlockView<Layout>(const_cast<std::byte*>(base_ + off));
    }

private:
    template <class Layout>
    friend class hal::RegisterWindow;

    Block(volatile std::byte* base, std::size_t len) noexcept : base_(base), len_(len) {}

    volatile std::byte* base_ = nullptr;
    std::size_t len_ = 0;
};

static_assert(!std::is_copy_constructible_v<Block> && !std::is_copy_assignable_v<Block>);
static_assert(std::is_nothrow_move_constructible_v<Block>);

}

namespace mister::hal {

template <class Layout>
std::optional<BlockView<Layout>> LwOffset::view_in(const reg::Block& lease) const noexcept {
    return lease.view<Layout>(v);
}

}
