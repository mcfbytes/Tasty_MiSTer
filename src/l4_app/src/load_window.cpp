// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/load_window.h"

#include <utility>

#include "hal/fabric_region.h"
#include "infra/byte_offset.h"
#include "infra/prelude.h"

namespace mister::app {

template <class Owner>
Ex<LoadWindow<Owner>> LoadWindow<Owner>::open(
    const ILoadWindowMap<Owner>& map,
    const hal::FpgaAperture& aperture,
    os::PhysAddr addr,
    std::uint64_t len
) {
    TASTY_SEAT_BODY(SeatOwner);
    const auto region = aperture.resolve(addr, len);
    if (!region)
        return std::unexpected(region.error());
    auto mem = map.map(*region);
    if (!mem)
        return std::unexpected(mem.error());
    return LoadWindow(std::move(*mem));
}

template <class Owner>
Ex<std::size_t> LoadWindow<Owner>::write(std::size_t off, std::span<const std::byte> src) {
    TASTY_SEAT_BODY(SeatOwner);
    return mem_.write_at(off, src);
}

template <class Owner>
Ex<std::size_t> LoadWindow<Owner>::write_lanes(
    std::size_t off,
    std::span<const std::byte> src,
    std::size_t stride
)
    requires std::same_as<Owner, seat_owner::Main>
{
    TASTY_SEAT_BODY(SeatOwner);
    return mem_.write_lanes(infra::ByteOffset{off}, src, stride);
}

template <class Owner>
Ex<std::size_t> LoadWindow<Owner>::read(std::size_t off, std::span<std::byte> dst) const {
    TASTY_SEAT_BODY(SeatOwner);
    return mem_.read_at(off, dst);
}

template <class Owner>
void LoadWindow<Owner>::publish() noexcept {
    TASTY_SEAT_BODY(SeatOwner);
    mem_.publish();
}

template <class Owner>
std::size_t LoadWindow<Owner>::size() const noexcept {
    TASTY_SEAT_BODY(SeatOwner);
    return mem_.region().len;
}

template <class Owner>
void LoadWindow<Owner>::handoff() noexcept
    requires std::same_as<Owner, seat_owner::Main>
{
    TASTY_SEAT_BODY(SeatOwner);
    mem_.handoff();
}

template class LoadWindow<seat_owner::Main>;
template class LoadWindow<seat_owner::Io>;

}
