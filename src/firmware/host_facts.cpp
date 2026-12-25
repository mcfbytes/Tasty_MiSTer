// SPDX-License-Identifier: GPL-3.0-or-later
#include "host_facts.h"

#include <chrono>
#include <cstddef>
#include <ctime>
#include <optional>
#include <string_view>
#include <utility>

#include "app/hd/hd_status_slots.h"
#include "app/host_vitals.h"
#include "infra/parse_int.h"
#include "infra/seat.h"
#include "svc/connect/bt_presence.h"
#include "ui/connect_port.h"
#include "ui/menu_model.h"
#include "ui/status_bar_facts.h"
#include "ui/status_port.h"
#include "ui/system_facts.h"

namespace mister::fw {

namespace {

std::optional<std::chrono::sys_days> build_day_of(std::string_view yymmdd) noexcept {
    constexpr std::size_t kField = 2;
    constexpr std::size_t kMonthAt = kField;
    constexpr std::size_t kDayAt = kMonthAt + kField;
    constexpr int kCentury = 2000;
    if (yymmdd.size() != kDayAt + kField)
        return std::nullopt;
    constexpr infra::Radix kDec = infra::Radix::Decimal;
    const auto yy = infra::parse_int<int>(yymmdd.substr(0, kField), kDec);
    const auto mm = infra::parse_int<unsigned>(yymmdd.substr(kMonthAt, kField), kDec);
    const auto dd = infra::parse_int<unsigned>(yymmdd.substr(kDayAt, kField), kDec);
    if (!yy || !mm || !dd)
        return std::nullopt;
    const std::chrono::year_month_day ymd{
        std::chrono::year{kCentury + *yy},
        std::chrono::month{*mm},
        std::chrono::day{*dd}
    };
    if (!ymd.ok())
        return std::nullopt;
    return std::chrono::sys_days{ymd};
}

}

HostFacts::HostFacts(
    BootFacts boot,
    const ui::ConnectPort& connect,
    const ui::StatusPort& status,
    const ui::MenuModel& menu
) noexcept
    : boot_(std::move(boot)),
      build_day_(build_day_of(boot_.version.view())),
      connect_(connect),
      status_(status),
      menu_(menu) {}

ui::HostSample HostFacts::snapshot() {
    TASTY_SEAT_BODY(HostFacts);

    ui::HostSample out{};
    ui::SystemFacts& sys = out.sys;
    ui::StatusBarFacts& bar = out.bar;

    sys.version = boot_.version;
    sys.os_version = boot_.os_version;
    sys.kernel = boot_.kernel;
    sys.kernel_release = boot_.kernel_release;
    sys.storage_usb = boot_.storage_usb;
    sys.storage_sd_fallback = boot_.storage_sd_fallback;
    (void)sys.board.assign(boot_.board.view());

    if (const std::optional<app::HostVitals>& vitals = status_.vitals()) {
        for (const std::optional<app::VitalsMount>& mount : vitals->mounts) {
            if (mount && mount->holds_games && mount->space) {
                avail_ = mount->space->free;
                break;
            }
        }
        usb_mounted_ = vitals->usb_drive_mounted;
    }
    sys.avail = avail_;
    sys.usb_mounted = usb_mounted_;

    const std::time_t now = std::time(nullptr);
    struct tm tmv{};
    if (::localtime_r(&now, &tmv) != nullptr) {
        char text[decltype(bar.clock)::kBufSize] = {};
        (void)std::strftime(text, sizeof text, "%b %d %a%H:%M:%S", &tmv);
        (void)bar.clock.assign(std::string_view{text});

        if (build_day_ && std::chrono::system_clock::from_time_t(now) >= *build_day_) {
            char digits[app::hd::HdClockText::kBufSize] = {};
            (void)std::strftime(digits, sizeof digits, "%H:%M", &tmv);
            (void)bar.hd_clock.assign(std::string_view{digits});
        }
    }
    bar.splash = !splash_spent_;
    splash_spent_ = true;

    const ui::ConnectViews& views = connect_.views();
    if (views.net) {

        bar.net_wired = views.net->summary.eth0_address.has_value();
        bar.net_wifi = views.net->summary.wlan_address.has_value();
    }

    if (!menu_.bt_pairing_active()) {
        bt_up_ = views.bt
            && views.bt->presence == svc::connect::BtPresence::Ready
            && views.bt->powered;
    }
    bar.bluetooth = bt_up_;
    return out;
}

}
