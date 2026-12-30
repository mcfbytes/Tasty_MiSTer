// SPDX-License-Identifier: GPL-3.0-or-later
#include "menu_front.h"

#include <memory>
#include <utility>

#include "boot_parts.h"
#include "ground.h"
#include "hal/board_regions.h"
#include "menu_block.h"
#include "menu_seats.h"
#include "menu_wires.h"

namespace mister::fw {

namespace {

bool composes_launcher(const BootParts& plat) noexcept {
    return hal::BoardRegions::aperture_region(plat.regions, hal::RegionId::ScalerOut)
        || hal::BoardRegions::hps_region(plat.regions, hal::RegionId::ScalerOut);
}

}

std::unique_ptr<ModeFront> MenuWires::front(
    const BootParts& plat,
    Ground& ground,
    std::optional<os::ProcessTitle> title
) {
    return std::make_unique<MenuFront>(plat, std::move(title), ground, *this);
}

FatalPath MenuWires::fatal_path() const noexcept {
    return hd_fatal.generation().held() ? FatalPath::Held : FatalPath::Clear;
}

std::unique_ptr<LatchedSeats> MenuFront::seats(const BootParts& plat, DeviceBlock& device) {
    const DeviceBlock::Parts parts = device.parts();
    return std::make_unique<MenuSeats>(plat, parts, device.verdict(), wires_, composed_);
}

std::unique_ptr<ModeFace> MenuFront::face(const BootParts& plat, DeviceBlock& device, HdSeat hd) {
    const DeviceBlock::Parts parts = device.parts();
    return std::make_unique<MenuBlock>(
        plat,
        parts,
        wires_,
        hd,
        title_ ? infra::OptRef<os::ProcessTitle>{*title_} : infra::OptRef<os::ProcessTitle>{}
    );
}

MenuFront::MenuFront(
    const BootParts& plat,
    std::optional<os::ProcessTitle> title,
    Ground& ground,
    MenuWires& wires
)
    : launcher_{wires.launcher, ground.wakes.launcher_wake},
      title_{std::move(title)},
      composed_{composes_launcher(plat)},
      wires_{wires} {}

DeviceBlock::Parts::Frontend MenuFront::device_front() noexcept {
    if (composed_)
        return launcher_.device_front();
    return launcher_.console_front();
}

infra::OptRef<app::launcher::ScanoutRelay> MenuFront::scanout() noexcept {
    if (!composed_)
        return {};
    return infra::OptRef<app::launcher::ScanoutRelay>{launcher_.scanout_relay_};
}

}
