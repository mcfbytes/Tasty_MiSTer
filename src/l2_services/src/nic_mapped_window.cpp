// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/nic_mapped_window.h"

#include <array>
#include <span>
#include <utility>

namespace mister::svc {

Ex<hal::FpgaMemory> NicMappedWindow::map_(infra::OptRef<const hal::FabricRegion> at) const {
    if (!at)
        return hal::FpgaMemory::map(page_);
    const auto region = aperture_.region_of(*at);
    if (!region)
        return std::unexpected(region.error());
    return hal::FpgaMemory::map_window(node_, *region);
}

Ex<void> NicMappedWindow::open(infra::OptRef<const hal::FabricRegion> at) {
    TASTY_SEAT_BODY(NicMappedWindow);
    auto mapped = map_(at);
    if (!mapped)
        return std::unexpected(mapped.error());
    mapped_.emplace(std::move(*mapped));
    return {};
}

INicWindow& NicMappedWindow::window() noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    return *this;
}

void NicMappedWindow::close() noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    mapped_.reset();
}

std::byte NicMappedWindow::load(infra::ByteOffset at) const noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    std::array<std::byte, 1> b{};
    (void)mapped_->read_at(at, b);
    return b[0];
}

void NicMappedWindow::store(infra::ByteOffset at, std::byte b) noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    const std::array<std::byte, 1> one{b};
    (void)mapped_->write_at(at, one);
}

NicSlotWord NicMappedWindow::load_slot(infra::ByteOffset at) const noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    std::array<std::byte, NicSlotWord::kBytes> b{};
    (void)mapped_->read_at(at, b);
    return NicSlotWord::load(b);
}

void NicMappedWindow::store_slot(infra::ByteOffset at, NicSlotWord w) noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    std::array<std::byte, NicSlotWord::kBytes> b{};
    w.store(b);
    (void)mapped_->write_at(at, b);
}

void NicMappedWindow::copy_out(infra::ByteOffset at, std::span<std::byte> dst) const noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    (void)mapped_->read_at(at, dst);
}

void NicMappedWindow::copy_in(infra::ByteOffset at, std::span<const std::byte> src) noexcept {
    TASTY_SEAT_BODY(NicMappedWindow);
    (void)mapped_->write_at(at, src);
}

}
