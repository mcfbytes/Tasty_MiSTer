// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/system_pane.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/hd/icon_id.h"
#include "app/host_vitals.h"
#include "app/status_demand.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "proto/types.h"
#include "ui/free_space.h"
#include "ui/page_context.h"
#include "ui/status_pane.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"
#include "ui/status_port.h"

#include "status_words.h"

namespace mister::ui {

namespace {

using app::hd::IconId;

constexpr std::string_view kYes = "Yes";
constexpr std::string_view kNo = "No";
constexpr std::string_view kFreeOf = " free of ";
constexpr std::string_view kMhz = " MHz";

std::string_view sdram_word(proto::OsdMask cfg) {
    if (!cfg.intersects(proto::kSdramPresent))
        return "Not detected";
    const proto::OsdMask size = cfg.only(proto::kSdramSizeBits);
    if (size == proto::kSdramSize128)
        return "128 MB";
    if (size == proto::kSdramSize64)
        return "64 MB";
    if (size == proto::kSdramSize32)
        return "32 MB";
    return "Other size";
}

}

SystemPane::SystemPane(const HdPlanInputs& in)
    : StatusPaneOf(in, Brief{.title = "System", .status = app::StatusDemand::vitals()}, layout_()) {
    TASTY_SEAT_BODY(SystemPane);
}

auto SystemPane::layout_() -> Layout {
    Layout out;
    for (const SysItem item :
         {SysItem::Firmware,
          SysItem::Board,
          SysItem::Linux,
          SysItem::Kernel,
          SysItem::RealTime,
          SysItem::Sdram,
          SysItem::Uptime})
        out.add(item);
    for (std::size_t i = 0; i < app::HostVitals::kCpus; ++i)
        out.add(SysItem::CpuLoad, PaneUnit{i});
    for (const SysItem item : {SysItem::CpuSpeed, SysItem::Memory, SysItem::FirmwareMemory})
        out.add(item);
    return out;
}

bool SystemPane::do_shown(const StatusPaneParts& parts, SysItem item, PaneUnit unit) const {
    if (item != SysItem::CpuLoad || unit == PaneUnit{})
        return true;
    const infra::OptRef<const app::HostVitals> held = parts.vitals();
    return held && infra::at_index(held->cpu_load, unit).has_value();
}

auto SystemPane::do_line(const StatusPaneParts& parts, SysItem item, PaneUnit unit) const -> Line {
    const infra::OptRef<const app::HostVitals> held = parts.vitals();
    const std::string waiting = parts.unanswered(parts.port_wired());
    switch (item) {
        case SysItem::Firmware:
            return Line{.label = "Firmware", .value = std::string{parts.ctx().sys.version.view()}};
        case SysItem::Board:
            return Line{
                .label = "Board",
                .value = parts.ctx().sys.board.empty() ? std::string{kUnknown}
                                                       : std::string{parts.ctx().sys.board.view()}
            };
        case SysItem::Linux:
            return Line{
                .label = "Linux image",
                .value = std::string{parts.ctx().sys.os_version.view()}
            };
        case SysItem::Kernel:
            return Line{
                .label = "Kernel",
                .value = parts.ctx().sys.kernel_release.empty()
                    ? std::string{kUnknown}
                    : std::string{parts.ctx().sys.kernel_release.view()}
            };
        case SysItem::RealTime: {
            std::string_view word = kUnknown;
            if (parts.ctx().sys.kernel == KernelRt::PreemptRt)
                word = kYes;
            if (parts.ctx().sys.kernel == KernelRt::NotRt)
                word = kNo;

            const bool rt = parts.ctx().sys.kernel == KernelRt::PreemptRt;
            return Line{
                .label = "Real-time kernel",
                .value = std::string{word},
                .value_icon = rt ? IconId::RealTime : IconId::None
            };
        }
        case SysItem::Sdram: {
            const proto::OsdMask cfg = parts.ctx().session.sdram_cfg;
            const bool fitted = cfg.intersects(proto::kSdramPresent);
            return Line{
                .label = "SDRAM module",
                .value = std::string{sdram_word(cfg)},
                .value_icon = fitted ? IconId::Sdram : IconId::None
            };
        }
        case SysItem::Uptime:
            return Line{
                .label = "Uptime",
                .value = held && held->uptime ? status_span_text(held->uptime->since_boot())
                                              : waiting
            };
        case SysItem::CpuLoad: {
            const bool known = held && infra::at_index(held->cpu_load, unit).has_value();
            std::string value = waiting;
            if (known)
                value = std::string{infra::at_index(held->cpu_load, unit)->text().view()} + '%';
            return Line{
                .label = "CPU " + std::string{unit.number().view()} + " load",
                .value = std::move(value)
            };
        }
        case SysItem::CpuSpeed: {
            std::string value = waiting;
            if (held) {
                value = held->cpu_speed
                    ? std::string{held->cpu_speed->mhz_text().view()} + std::string{kMhz}
                    : std::string{kUnknown};
            }
            return Line{.label = "CPU speed", .value = std::move(value)};
        }
        case SysItem::Memory: {
            std::string value = waiting;
            if (held && held->memory)
                value = format_free_space(held->memory->free, FreeSpaceStyle::Hd)
                    + std::string{kFreeOf}
                    + format_free_space(held->memory->total, FreeSpaceStyle::Hd);
            return Line{.label = "Memory", .value = std::move(value)};
        }
        case SysItem::FirmwareMemory: {
            std::string value = waiting;
            if (parts.ctx().status_port && parts.ctx().status_port->rss()) {
                value = format_free_space(*parts.ctx().status_port->rss(), FreeSpaceStyle::Hd);
                if (const std::optional<proto::FileSize> ceiling = parts.ctx()
                                                                       .status_port->rss_ceiling())
                    value += std::string{kOf} + format_free_space(*ceiling, FreeSpaceStyle::Hd);
            }
            return Line{.label = "Firmware memory", .value = std::move(value)};
        }
    }
    return Line{};
}

}
