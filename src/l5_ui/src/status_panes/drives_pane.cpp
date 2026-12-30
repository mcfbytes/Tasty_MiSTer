// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/drives_pane.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "app/status_demand.h"
#include "infra/hex_text.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "ui/free_space.h"
#include "ui/page_context.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"

#include "status_words.h"

namespace mister::ui {

namespace {

using app::hd::IconId;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kNotProbed = "Not probed";
constexpr std::string_view kReadOnly = " (read-only)";
constexpr std::string_view kMaker = "ID 0x";

struct MakerName {
    os::CardMaker maker;
    std::string_view name;
};

constexpr std::array<MakerName, 13> kMakers{{
    {os::CardMaker{0x01}, "Panasonic"},
    {os::CardMaker{0x02}, "Toshiba"},
    {os::CardMaker{0x03}, "SanDisk"},
    {os::CardMaker{0x1B}, "Samsung"},
    {os::CardMaker{0x1D}, "ADATA"},
    {os::CardMaker{0x27}, "Phison"},
    {os::CardMaker{0x28}, "Lexar"},
    {os::CardMaker{0x31}, "Silicon Power"},
    {os::CardMaker{0x41}, "Kingston"},
    {os::CardMaker{0x74}, "Transcend"},
    {os::CardMaker{0x76}, "Patriot"},
    {os::CardMaker{0x82}, "Sony"},
    {os::CardMaker{0x9F}, "Taishin"},
}};

std::string maker_text(os::CardMaker maker) {
    for (const MakerName& known : kMakers)
        if (known.maker == maker)
            return std::string{known.name};
    std::string out{kMaker};
    out += maker.hex_text().c_str();
    return out;
}

}

DrivesPane::DrivesPane(const HdPlanInputs& in)
    : StatusPaneOf(in, Brief{.title = "Drives", .status = app::StatusDemand::vitals()}, layout_()) {
    TASTY_SEAT_BODY(DrivesPane);
}

auto DrivesPane::layout_() -> Layout {
    Layout out;
    out.add(DrvItem::Root);
    out.add(DrvItem::Fallback);
    for (const DrvItem item :
         {DrvItem::CardHeader, DrvItem::CardSize, DrvItem::CardName, DrvItem::CardMaker})
        out.add(item);
    for (std::size_t i = 0; i < app::HostVitals::kMounts; ++i) {
        for (const DrvItem item :
             {DrvItem::MountHeader,
              DrvItem::Device,
              DrvItem::MountedAt,
              DrvItem::Format,
              DrvItem::Size,
              DrvItem::Free})
            out.add(item, PaneUnit{i});
    }
    out.add(DrvItem::Games);
    return out;
}

bool DrivesPane::do_shown(
    const StatusPaneParts& parts,
    DrvItem item,
    PaneUnit unit,
    const PageView& at
) const {
    const infra::OptRef<const app::HostVitals> held = parts.vitals(at);
    switch (item) {
        case DrvItem::Root:
        case DrvItem::Games:
            return true;
        case DrvItem::Fallback:
            return at.ctx.sys.storage_sd_fallback;
        case DrvItem::CardHeader:
        case DrvItem::CardSize:
        case DrvItem::CardName:
        case DrvItem::CardMaker:
            return !held || held->card.has_value();
        case DrvItem::MountHeader:
        case DrvItem::Device:
        case DrvItem::MountedAt:
        case DrvItem::Format:
        case DrvItem::Free:
            return held && infra::at_index(held->mounts, unit).has_value();
        case DrvItem::Size:
            return held
                && infra::at_index(held->mounts, unit)
                && infra::at_index(held->mounts, unit)->space;
    }
    return true;
}

auto DrivesPane::do_line(
    const StatusPaneParts& parts,
    DrvItem item,
    PaneUnit unit,
    const PageView& at
) const -> Line {
    const infra::OptRef<const app::HostVitals> held = parts.vitals(at);
    const std::string waiting = parts.unanswered(parts.port_wired(at), at);
    const auto card_line = [&](std::string_view label, auto&& say) {
        if (!held)
            return Line{.label = std::string{label}, .value = waiting};
        if (!held->card)
            return Line{.label = std::string{label}, .value = parts.unanswered(false, at)};
        return Line{.label = std::string{label}, .value = say(*held->card)};
    };
    const auto mount = [&]() -> infra::OptRef<const app::VitalsMount> {
        if (!held || !unit.below(app::HostVitals::kMounts) || !infra::at_index(held->mounts, unit))
            return {};
        return infra::OptRef<const app::VitalsMount>{*infra::at_index(held->mounts, unit)};
    };
    switch (item) {
        case DrvItem::Root:
            return Line{
                .label = "Root drive",
                .value = at.ctx.sys.storage_usb ? "USB drive" : "SD card",
                .value_icon = at.ctx.sys.storage_usb ? IconId::UsbDrive : IconId::SdCard
            };
        case DrvItem::Fallback:
            return Line{.kind = RowKind::Text, .label = "No USB found, using SD card"};
        case DrvItem::CardHeader:
            return Line{.kind = RowKind::Header, .label = "SD card"};
        case DrvItem::CardSize:
            return card_line("Size", [](const app::VitalsCard& c) {
                return format_free_space(c.size, FreeSpaceStyle::Hd);
            });
        case DrvItem::CardName:
            return card_line("Card name", [](const app::VitalsCard& c) {
                return c.name.view().empty() ? std::string{kUnknown} : std::string{c.name.view()};
            });
        case DrvItem::CardMaker:
            return card_line("Maker", [](const app::VitalsCard& c) { return maker_text(c.maker); });
        case DrvItem::MountHeader:
            return Line{
                .kind = RowKind::Header,
                .label = "Drive " + std::string{unit.number().view()}
            };
        case DrvItem::Device:
        case DrvItem::MountedAt:
        case DrvItem::Format:
        case DrvItem::Size:
        case DrvItem::Free: {
            const infra::OptRef<const app::VitalsMount> m = mount();
            if (!m)
                return Line{};
            if (item == DrvItem::Device)
                return Line{
                    .label = "Device",
                    .value = std::string{m->row.device.view()},
                    .value_icon = m->row.kind == os::MountKind::NetworkShare ? IconId::NetShare
                                                                             : IconId::None
                };
            if (item == DrvItem::MountedAt)
                return Line{.label = "Mounted at", .value = std::string{m->row.mount_point.view()}};
            if (item == DrvItem::Format) {
                std::string value{m->row.fs_type.view()};
                if (m->row.read_only)
                    value += kReadOnly;
                return Line{.label = "Format", .value = std::move(value)};
            }
            if (item == DrvItem::Size)
                return Line{
                    .label = "Size",
                    .value = m->space ? format_free_space(m->space->total, FreeSpaceStyle::Hd)
                                      : std::string{kNotProbed}
                };
            return Line{
                .label = "Free space",
                .value = m->space ? format_free_space(m->space->free, FreeSpaceStyle::Hd)
                                  : std::string{kNotProbed}
            };
        }
        case DrvItem::Games: {
            if (!held)
                return Line{.label = "Games folder", .value = waiting};
            for (const std::optional<app::VitalsMount>& m : held->mounts)
                if (m && m->holds_games)
                    return Line{
                        .label = "Games folder",
                        .value = std::string{m->row.mount_point.view()}
                    };
            return Line{.label = "Games folder", .value = "Not found"};
        }
    }
    return Line{};
}

}
