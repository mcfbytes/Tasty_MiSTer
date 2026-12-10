// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/system_report.h"

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>

#include "app/ini_problems.h"
#include "infra/decimal_text.h"
#include "os/clock.h"
#include "os/connect/ipv4_addr.h"
#include "ui/connect_port.h"
#include "ui/connect_views.h"
#include "ui/free_space.h"
#include "ui/hd_devices_plan.h"
#include "ui/page_context.h"
#include "ui/privacy_mask.h"
#include "ui/status_port.h"

namespace mister::ui {
namespace {

constexpr std::string_view kYes = "yes";
constexpr std::string_view kNo = "no";
constexpr std::string_view kUnknown = "unknown";
constexpr std::string_view kNone = "none";
constexpr std::string_view kFilePrefix = "system-report-";
constexpr std::string_view kFileSuffix = ".txt";
constexpr char kClockSeparator = ':';

PrivacyMask report_mask() noexcept {
    return PrivacyMask::of(true);
}

std::string heading(std::string_view title) {
    std::string text{"== "};
    text.append(title).append(" ==\n");
    return text;
}

struct ReportLine {
    std::string_view key;
    std::string_view value;
};

std::string report_line(ReportLine line) {
    std::string text{line.key};
    text.append(": ").append(line.value).push_back('\n');
    return text;
}

std::string_view yes_no(bool v) noexcept {
    return v ? kYes : kNo;
}

std::string_view rt_word(KernelRt rt) noexcept {
    switch (rt) {
        case KernelRt::PreemptRt:
            return "PREEMPT_RT";
        case KernelRt::NotRt:
            return "not real-time";
        case KernelRt::Unknown:
            break;
    }
    return kUnknown;
}

std::string versions_section(const PageContext& ctx) {
    std::string out = heading("Versions");
    out += report_line({.key = "Firmware", .value = ctx.sys.version.view()});
    out += report_line({.key = "Image", .value = ctx.sys.os_version.view()});
    out += report_line({.key = "Board", .value = ctx.sys.board.view()});
    out += report_line(
        {.key = "Kernel",
         .value = ctx.sys.kernel_release.empty() ? kUnknown : ctx.sys.kernel_release.view()}
    );
    out += report_line({.key = "Real-time", .value = rt_word(ctx.sys.kernel)});
    return out;
}

std::string session_section(const PageContext& ctx) {
    std::string out = heading("Session");
    out += report_line({.key = "Menu core", .value = yes_no(ctx.session.front_end)});
    out += report_line({.key = "Core loaded", .value = yes_no(ctx.session.core_loaded)});
    out += report_line(
        {.key = "Core", .value = ctx.session.core_dir.empty() ? kNone : ctx.session.core_dir.view()}
    );
    return out;
}

std::string storage_section(const PageContext& ctx) {
    std::string out = heading("Storage");
    out += report_line({.key = "Games on", .value = ctx.sys.storage_usb ? "USB" : "SD card"});
    out += report_line({.key = "SD fallback", .value = yes_no(ctx.sys.storage_sd_fallback)});
    out += report_line({.key = "USB mounted", .value = yes_no(ctx.sys.usb_mounted)});
    out += report_line(
        {.key = "Free space", .value = format_free_space(ctx.sys.avail, FreeSpaceStyle::Hd)}
    );
    return out;
}

std::string network_section(const PageContext& ctx) {
    std::string out = heading("Network");
    out += report_line({.key = "Wired", .value = yes_no(ctx.status.net_wired)});
    out += report_line({.key = "Wi-Fi", .value = yes_no(ctx.status.net_wifi)});
    out += report_line({.key = "Bluetooth", .value = yes_no(ctx.status.bluetooth)});
    if (!ctx.connect)
        return out;
    const ConnectViews& views = ctx.connect->views();
    const PrivacyMask mask = report_mask();
    if (views.net && views.net->summary.lan_address)
        out += report_line(
            {.key = "LAN address", .value = views.net->summary.lan_address->text().view()}
        );
    if (!views.wifi)
        return out;
    if (views.wifi->ssid)
        out += report_line(
            {.key = "Wi-Fi name",
             .value = mask.shown(PrivateKind::WifiName, views.wifi->ssid->display().view(), false)}
        );
    if (views.wifi->bssid)
        out += report_line(
            {.key = "Wi-Fi access point",
             .value = mask.shown(PrivateKind::Bssid, views.wifi->bssid->format().view(), false)}
        );
    return out;
}

std::string controllers_section(const PageContext& ctx) {
    std::string out = heading("Controllers");
    const app::input::DeviceRoster* roster = controller_roster(ctx);
    if (!roster || roster->listed().empty()) {
        out += report_line({.key = "Listed", .value = kNone});
        return out;
    }
    for (const auto& entry : roster->entries) {
        if (!entry)
            break;
        std::string line{device_name_shown(report_mask(), *entry)};
        line.append(" (").append(device_kind_word(entry->kind));
        line.append(", ").append(device_bus_word(entry->bus)).push_back(')');
        if (entry->player)
            line.append(" ").append(player_word(*entry->player));
        out.append(line).push_back('\n');
    }
    return out;
}

std::string ini_section(const PageContext& ctx) {
    std::string out = heading("INI problems");
    const app::IniProblems* held = ctx.status_port ? ctx.status_port->ini_problems() : nullptr;
    if (!held) {
        out += report_line({.key = "Log", .value = kUnknown});
        return out;
    }
    out += report_line({.key = "Unreadable", .value = yes_no(held->unreadable)});
    out += report_line({.key = "Errors", .value = infra::DecimalText{held->log.count}.view()});
    for (std::size_t i = 0; i < held->log.count; ++i)
        out.append(held->log.errors[i].text.view()).push_back('\n');
    out += report_line(
        {.key = "Findings", .value = infra::DecimalText{held->findings.kept().size()}.view()}
    );
    return out;
}

}

std::string SystemReport::compose(const PageContext& ctx) {
    TASTY_SEAT_BODY(SystemReport);
    std::string out = versions_section(ctx);
    for (const std::string& section :
         {session_section(ctx),
          storage_section(ctx),
          network_section(ctx),
          controllers_section(ctx),
          ini_section(ctx)})
        out.append("\n").append(section);
    return out;
}

std::string SystemReport::file_rel(const PageContext& ctx) {
    TASTY_SEAT_BODY(SystemReport);
    std::string name{kDirRel};
    name.push_back('/');
    name.append(kFilePrefix);
    for (const char c : ctx.status.hd_clock.view())
        if (c != kClockSeparator)
            name.push_back(c);
    if (!ctx.status.hd_clock.empty())
        name.push_back('-');
    const std::chrono::seconds up = ctx.clock
        ? std::chrono::duration_cast<std::chrono::seconds>(os::since_boot(ctx.clock->now()))
        : std::chrono::seconds{};
    name.append("up").append(infra::DecimalText{up.count()}.view()).push_back('s');
    name.append(kFileSuffix);
    return name;
}

}
