// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/sys_info_box.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <ratio>
#include <string_view>

#include "app/video_pump.h"
#include "infra/decimal_text.h"
#include "os/clock.h"
#include "ui/centre_in.h"
#include "ui/connect_port.h"
#include "ui/page_context.h"
#include "ui/status_port.h"

namespace mister::ui {

namespace {

constexpr proto::OsdRow kTopRow{2};
constexpr proto::OsdRow kFirstNetRow{3};
constexpr proto::OsdRow kSecondNetRow{4};
constexpr proto::OsdRow kSpacerRow{5};
constexpr proto::OsdRow kUpperRow{6};
constexpr proto::OsdRow kLowerRow{7};
constexpr proto::OsdRow kBottomRow{8};

constexpr std::size_t kInner = 27;
constexpr std::string_view kTopLeft = "\x80";
constexpr std::string_view kTopRight = "\x82";
constexpr std::string_view kBottomLeft = "\x85";
constexpr std::string_view kBottomRight = "\x84";
constexpr std::string_view kSide = "\x83";
constexpr char kRule = '\x81';

constexpr std::string_view kWiredMark = "\x1c IP: ";
constexpr std::string_view kWifiMark = "\x1d IP: ";
constexpr std::string_view kBatteryMark = "\x1f ";
constexpr std::string_view kChargingMark = " \x12 ";
constexpr std::string_view kDischargingMark = " \x13 ";
constexpr std::string_view kNoNetwork = "No network";
constexpr std::string_view kNotCharging = "Not charging";
constexpr std::string_view kNoAnswer = "n/a";

constexpr std::uint8_t kTurns = 4;
constexpr std::uint8_t kFirstBatteryTurn = 2;

using svc::video::FabricTicks;

constexpr float kTicksPerSecond = static_cast<float>(FabricTicks::period::den);
constexpr float kTicksPerMilli = kTicksPerSecond / static_cast<float>(std::milli::den);

float rate_of(FabricTicks period, float ticks) {
    return period == FabricTicks::zero() ? 0.f : ticks / static_cast<float>(period.count());
}

std::string rule(std::string_view left, std::string_view right) {
    std::string out{left};
    out.append(kInner, kRule);
    out += right;
    return out;
}

std::string boxed(std::string_view text) {
    const std::string_view shown = text.substr(0, kInner);
    std::string out(kInner, ' ');
    out.replace(CentreIn{kInner}.before(shown.size()), shown.size(), shown);
    return std::string{kSide}.append(out).append(kSide);
}

std::string address_line(std::string_view mark, const os::connect::Ipv4Addr& addr) {
    return std::string{mark}.append(addr.text().view());
}

std::string mode_line(
    svc::Resolution size,
    bool interlaced,
    double middle,
    const char* unit,
    float hertz
) {
    constexpr std::size_t kSizeCap = 24;
    constexpr std::size_t kLineCap = 64;
    std::array<char, kSizeCap> name{};
    std::snprintf(
        name.data(),
        name.size(),
        "%ux%u%s",
        size.width,
        size.height,
        interlaced ? "i" : ""
    );
    std::array<char, kLineCap> line{};
    std::snprintf(
        line.data(),
        line.size(),
        "%9s %6.2f%s %5.1fHz",
        name.data(),
        middle,
        unit,
        static_cast<double>(hertz)
    );
    return std::string{line.data()};
}

std::string core_line(const app::VideoModes& m) {
    return mode_line(
        m.core,
        m.interlaced,
        static_cast<double>(rate_of(m.line, kTicksPerMilli)),
        "KHz",
        rate_of(m.frame, kTicksPerSecond)
    );
}

std::string output_line(const app::VideoModes& m) {
    if (m.output == svc::Resolution{})
        return {};
    return mode_line(
        m.output,
        false,
        m.clock ? m.clock->mhz() : 0.0,
        "MHz",
        rate_of(m.output_frame, kTicksPerSecond)
    );
}

std::string charge_line(const os::SmartBattery& b) {
    std::string out{kBatteryMark};
    if (b.charge) {
        out.append(b.charge->text().view()).append("%");
    } else {
        out += kNoAnswer;
    }
    if (b.held)
        out.append(" ").append(b.held->text().view()).append("mAh");
    if (b.voltage) {
        out.append(" ").append(b.voltage->volts().view()).append(".");
        out.append(b.voltage->tenth().view()).append("V");
    }
    return out;
}

std::string eta_text(std::chrono::minutes left) {
    constexpr std::chrono::minutes kMinutesOnly{90};
    std::string out{", ETA: "};
    if (left < kMinutesOnly)
        return out.append(infra::DecimalText{left.count()}.view()).append("m");
    const auto hours = std::chrono::floor<std::chrono::hours>(left);
    const std::chrono::minutes past = left - hours;
    out.append(infra::DecimalText{hours.count()}.view()).append("h");
    constexpr std::chrono::minutes kTwoDigits{10};
    if (past < kTwoDigits)
        out += '0';
    return out.append(infra::DecimalText{past.count()}.view()).append("m");
}

std::string flow_line(const std::optional<os::SmartBattery::Flow>& flow) {
    if (!flow)
        return std::string{kNotCharging};
    const bool charging = flow->way == os::SmartBattery::Flow::Way::Charging;
    std::string out{charging ? kChargingMark : kDischargingMark};
    out.append(flow->rate.text().view()).append("mA");
    if (flow->left)
        out += eta_text(*flow->left);
    return out;
}

}

void SysInfoBox::open(PageContext& ctx) {
    TASTY_SEAT_BODY(SysInfoBox);
    *this = SysInfoBox{};
    tick(ctx);
}

void SysInfoBox::tick(PageContext& ctx) {
    TASTY_SEAT_BODY(SysInfoBox);
    if (const std::optional<svc::connect::NetView>& net = ctx.connect.views().net) {
        facts_.wired = net->summary.eth0_address;
        facts_.wifi = net->summary.wlan_address;
    }
    if (ctx.video)
        facts_.video = ctx.video->video_modes();

    if (ctx.clock ? !due_.expired(*ctx.clock) : turn_ != 0)
        return;
    if (ctx.clock)
        due_ = os::Deadline::in(*ctx.clock, kPeriod);
    Facts next = facts_;

    if (ctx.video)
        ctx.video->resample_geometry();
    next.battery.reset();
    if (ctx.status_port) {
        if (const std::optional<app::HostVitals>& vitals = ctx.status_port->vitals())
            next.battery = vitals->battery;
    }
    refresh(next);
}

void SysInfoBox::refresh(const Facts& facts) {
    TASTY_SEAT_BODY(SysInfoBox);
    facts_ = facts;
    turn_ = static_cast<std::uint8_t>((turn_ + 1) % kTurns);
}

bool SysInfoBox::battery_turn_() const noexcept {
    return facts_.battery.has_value() && turn_ >= kFirstBatteryTurn;
}

std::string SysInfoBox::upper_line_() const {
    return battery_turn_() ? charge_line(*facts_.battery) : core_line(facts_.video);
}

std::string SysInfoBox::lower_line_() const {
    return battery_turn_() ? flow_line(facts_.battery->flow) : output_line(facts_.video);
}

std::string SysInfoBox::row_text(proto::OsdRow row) const {
    TASTY_SEAT_BODY(SysInfoBox);
    if (row == kTopRow)
        return rule(kTopLeft, kTopRight);
    if (row == kFirstNetRow) {
        if (facts_.wired)
            return boxed(address_line(kWiredMark, *facts_.wired));
        if (facts_.wifi)
            return boxed(address_line(kWifiMark, *facts_.wifi));
        return boxed(kNoNetwork);
    }
    if (row == kSecondNetRow) {
        const bool both = facts_.wired && facts_.wifi;
        return boxed(both ? address_line(kWifiMark, *facts_.wifi) : std::string{});
    }
    if (row == kSpacerRow)
        return boxed({});
    if (row == kUpperRow)
        return boxed(upper_line_());
    if (row == kLowerRow)
        return boxed(lower_line_());
    if (row == kBottomRow)
        return rule(kBottomLeft, kBottomRight);
    return {};
}

}
