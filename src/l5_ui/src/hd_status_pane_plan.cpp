// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_status_pane_plan.h"

#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "app/audio_pump.h"
#include "app/diag_counters.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/video_filter_desk.h"
#include "app/video_pump_stats.h"
#include "infra/decimal_text.h"
#include "infra/hex_text.h"
#include "infra/indexed_array.h"
#include "os/connect/net_if_facts.h"
#include "proto/types.h"
#include "svc/config.h"
#include "svc/config/ini_findings.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_traits.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_value.h"
#include "svc/parse_error.h"
#include "svc/types.h"
#include "ui/audio_filter_rows.h"
#include "ui/confirm_launch.h"
#include "ui/connect_port.h"
#include "ui/connect_text.h"
#include "ui/free_space.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/settings_port.h"
#include "ui/status_port.h"

namespace mister::ui {

std::string status_span_text(std::chrono::seconds span) {
    const auto days = std::chrono::duration_cast<std::chrono::days>(span);
    const auto hours = std::chrono::duration_cast<std::chrono::hours>(span - days);
    const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(span - days - hours);
    const auto join =
        [](auto big, std::string_view big_unit, auto small, std::string_view small_unit) {
            std::string out{infra::DecimalText{big.count()}.view()};
            out += big_unit;
            out += ' ';
            out += infra::DecimalText{small.count()}.view();
            out += small_unit;
            return out;
        };
    if (days.count() > 0)
        return join(days, "d", hours, "h");
    if (hours.count() > 0)
        return join(hours, "h", minutes, "m");
    return std::string{infra::DecimalText{minutes.count()}.view()} + 'm';
}

namespace {

using app::hd::IconId;
using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using svc::connect::NetView;

constexpr std::string_view kNone = "None";
constexpr std::string_view kUnknown = "Unknown";
constexpr std::string_view kYes = "Yes";
constexpr std::string_view kNo = "No";
constexpr std::string_view kOn = "On";
constexpr std::string_view kOff = "Off";
constexpr std::string_view kNotProbed = "Not probed";
constexpr std::string_view kRevealHelp = "Select shows this value until you leave the page.";
constexpr std::string_view kHideHelp = "Select hides this value again.";
constexpr std::string_view kOf = " of ";
constexpr std::string_view kFreeOf = " free of ";
constexpr std::string_view kMbps = " Mb/s";
constexpr std::string_view kMhz = " MHz";
constexpr std::string_view kUs = " us";
constexpr std::string_view kSlash = " / ";
constexpr std::string_view kReadOnly = " (read-only)";
constexpr std::string_view kMaker = "ID 0x";
constexpr svc::SettingNumber kAudio96k{1};
constexpr svc::SettingNumber kAudio48k{0};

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

template <std::integral I>
std::string digits(I n) {
    return std::string{infra::DecimalText{n}.view()};
}

std::string maker_text(os::CardMaker maker) {
    for (const MakerName& known : kMakers)
        if (known.maker == maker)
            return std::string{known.name};
    std::string out{kMaker};
    out += maker.hex_text().c_str();
    return out;
}

std::string_view net_kind_word(os::connect::NetIfKind kind) {
    switch (kind) {
        case os::connect::NetIfKind::Wired:
            return "Wired";
        case os::connect::NetIfKind::Wireless:
            return "Wi-Fi";
        case os::connect::NetIfKind::Other:
            break;
    }
    return "Other";
}

std::string_view source_word(os::connect::AddrSource source) {
    switch (source) {
        case os::connect::AddrSource::Dhcp:
            return "DHCP";
        case os::connect::AddrSource::Static:
            return "Static";
        case os::connect::AddrSource::Unknown:
            break;
    }
    return kUnknown;
}

bool is_global(const os::connect::Ipv6Addr& addr) {
    return !addr.is_link_local() && !addr.is_private();
}

std::string level_text(proto::Attenuation attenuation) {
    constexpr int kPositions = proto::Attenuation::kMax + 1;
    for (std::uint8_t step = 0; step <= proto::Attenuation::kMax; ++step) {
        if (attenuation == proto::Attenuation::of(step))
            return digits(kPositions - step) + std::string{kOf} + digits(kPositions);
    }
    return {};
}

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

std::string_view transmitter_word(const app::VideoPumpStats& stats) {
    if (stats.i2c_breaker_open)
        return "Fault";
    switch (stats.i2c) {
        case app::VideoI2cOutcome::Verified:
            return "OK";
        case app::VideoI2cOutcome::Failed:
        case app::VideoI2cOutcome::Ambiguous:
        case app::VideoI2cOutcome::Noemit:
            return "Fault";
        case app::VideoI2cOutcome::Absent:
            return "Not found";
        case app::VideoI2cOutcome::Present:
        case app::VideoI2cOutcome::Configured:
            return "Starting";
        case app::VideoI2cOutcome::Unwired:
            break;
    }
    return StatusWait::kUnavailable;
}

std::string_view state_word(app::hd::HdOsdStatus::State state) {
    switch (state) {
        case app::hd::HdOsdStatus::State::Off:
            return kOff;
        case app::hd::HdOsdStatus::State::Ready:
            return "Ready";
        case app::hd::HdOsdStatus::State::Showing:
            return "Showing";
        case app::hd::HdOsdStatus::State::Failed:
            break;
    }
    return "Failed";
}

std::string_view fail_word(app::hd::HdOsdStatus::Fail fail) {
    switch (fail) {
        case app::hd::HdOsdStatus::Fail::None:
            return kNone;
        case app::hd::HdOsdStatus::Fail::NoSlotWindow:
            return "Does not fit this mode";
        case app::hd::HdOsdStatus::Fail::RasterInit:
            return "Renderer start failed";
        case app::hd::HdOsdStatus::Fail::PortStuck:
            return "Port stuck";
        case app::hd::HdOsdStatus::Fail::Deadline:
            break;
    }
    return "Deadline missed";
}

std::string_view mapping_word(hal::FpgaMemory::Mapping mapping) {
    switch (mapping) {
        case hal::FpgaMemory::Mapping::DevMem:
            return "Memory device";
        case hal::FpgaMemory::Mapping::Uio:
            return "UIO";
        case hal::FpgaMemory::Mapping::Fbdev:
            break;
    }
    return "Framebuffer";
}

std::string timing_text(const app::LatStat& stat) {
    std::string out = digits(stat.last.count());
    out += kSlash;
    out += digits(stat.max.count());
    out += kUs;
    return out;
}

std::string link_word(const app::LinkCondition& link) {
    if (link.parked)
        return "Parked";
    if (link.starting)
        return "Starting";
    return link.live ? "Live" : "Idle";
}

std::string_view parse_kind_word(svc::ParseError::Kind kind) {
    switch (kind) {
        case svc::ParseError::Kind::UnknownOption:
            return "Unknown key";
        case svc::ParseError::Kind::NotANumber:
            return "Not a number";
        case svc::ParseError::Kind::OutOfRange:
            return "Out of range";
        case svc::ParseError::Kind::InvalidFormat:
            break;
    }
    return "Bad format";
}

std::string_view finding_word(svc::IniFinding::Kind kind) {
    switch (kind) {
        case svc::IniFinding::Kind::BeforeFirstSection:
            return "before the first section, never read";
        case svc::IniFinding::Kind::OutOfPlace:
            return "a key that cannot act in this section";
        case svc::IniFinding::Kind::ShadowsGlobal:
            return "[*] overrides [MiSTer]";
        case svc::IniFinding::Kind::RepeatedInGlobal:
            return "set again in [MiSTer]";
        case svc::IniFinding::Kind::kCount:
            break;
    }
    return "problem";
}

std::string line_text(svc::IniLineNo line) {
    return std::string{line.text().view()};
}

[[nodiscard]] constexpr bool reads_status_port(StatusPane pane) noexcept {
    switch (pane) {
        case StatusPane::Drives:
        case StatusPane::System:
        case StatusPane::VideoOutput:
        case StatusPane::LinkHealth:
        case StatusPane::MenuRenderer:
        case StatusPane::IniProblems:
            return true;
        case StatusPane::NetworkStatus:
        case StatusPane::Sound:
        case StatusPane::kCount:
            break;
    }
    return false;
}

}

HdStatusPanePlan::HdStatusPanePlan(const HdPlanInputs& in, StatusPane pane)
    : ctx_(in.ctx),
      pane_(pane),
      wait_(in.ctx.clock),
      all_(SlotRange::table(RowCount{})) {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    switch (pane) {
        case StatusPane::NetworkStatus:
            build_network_();
            break;
        case StatusPane::Drives:
            build_drives_();
            break;
        case StatusPane::System:
            build_system_();
            break;
        case StatusPane::VideoOutput:
            build_video_();
            break;
        case StatusPane::Sound:
            build_sound_();
            break;
        case StatusPane::IniProblems:
            build_ini_();
            break;
        case StatusPane::LinkHealth:
            build_link_();
            break;
        case StatusPane::MenuRenderer:
            build_renderer_();
            break;
        case StatusPane::kCount:
            break;
    }
    const RowCount count = RowCount::truncating(entries_.size());
    all_ = SlotRange::table(count);
    for (const RowIndex at : ui::rows(count))
        slots_.emplace_back(static_cast<IHdSlots&>(*this), SlotId::at(at));
    for (HdSlotRow& row : slots_)
        refs_.emplace_back(row);
}

void HdStatusPanePlan::add_(Item item, PaneUnit unit) {
    entries_.push_back(Entry{.item = item, .unit = unit});
}

void HdStatusPanePlan::build_network_() {
    add_(NetItem::Name);
    add_(NetItem::None);
    for (std::size_t i = 0; i < NetView::kInterfaces; ++i) {
        for (const NetItem item :
             {NetItem::Header,
              NetItem::Link,
              NetItem::Address,
              NetItem::Ipv6,
              NetItem::Ipv6More,
              NetItem::Mac,
              NetItem::Gateway,
              NetItem::From,
              NetItem::Lease})
            add_(item, PaneUnit{i});
    }
    for (std::size_t i = 0; i < NetView::kResolvers; ++i)
        add_(NetItem::Dns, PaneUnit{i});
}

void HdStatusPanePlan::build_drives_() {
    add_(DrvItem::Root);
    add_(DrvItem::Fallback);
    for (const DrvItem item :
         {DrvItem::CardHeader, DrvItem::CardSize, DrvItem::CardName, DrvItem::CardMaker})
        add_(item);
    for (std::size_t i = 0; i < app::HostVitals::kMounts; ++i) {
        for (const DrvItem item :
             {DrvItem::MountHeader,
              DrvItem::Device,
              DrvItem::MountedAt,
              DrvItem::Format,
              DrvItem::Size,
              DrvItem::Free})
            add_(item, PaneUnit{i});
    }
    add_(DrvItem::Games);
}

void HdStatusPanePlan::build_system_() {
    for (const SysItem item :
         {SysItem::Firmware,
          SysItem::Board,
          SysItem::Linux,
          SysItem::Kernel,
          SysItem::RealTime,
          SysItem::Sdram,
          SysItem::Uptime})
        add_(item);
    for (std::size_t i = 0; i < app::HostVitals::kCpus; ++i)
        add_(SysItem::CpuLoad, PaneUnit{i});
    for (const SysItem item : {SysItem::CpuSpeed, SysItem::Memory, SysItem::FirmwareMemory})
        add_(item);
}

void HdStatusPanePlan::build_video_() {
    for (const VidItem item :
         {VidItem::Core,
          VidItem::Output,
          VidItem::Display,
          VidItem::Vrr,
          VidItem::Hdr,
          VidItem::Range,
          VidItem::Direct,
          VidItem::Filter,
          VidItem::Transmitter})
        add_(item);
}

void HdStatusPanePlan::build_sound_() {
    for (const SndItem item :
         {SndItem::Rate, SndItem::Volume, SndItem::Core, SndItem::Mute, SndItem::Filter})
        add_(item);
}

void HdStatusPanePlan::build_link_() {
    for (const LnkItem item :
         {LnkItem::State,
          LnkItem::StaleSteps,
          LnkItem::StartDrops,
          LnkItem::Abandons,
          LnkItem::RefusedEdges,
          LnkItem::RefusedSteps,
          LnkItem::BlockErrors,
          LnkItem::BlockExpired,
          LnkItem::StatusRefusals,
          LnkItem::OffLinkOps,
          LnkItem::RoundTiming,
          LnkItem::RingDrops,
          LnkItem::Deadlines,
          LnkItem::Heartbeat,
          LnkItem::SlowRounds})
        add_(item);
}

void HdStatusPanePlan::build_renderer_() {
    for (const RenItem item :
         {RenItem::State,
          RenItem::Failure,
          RenItem::FrameRate,
          RenItem::Skipped,
          RenItem::Render,
          RenItem::Copy,
          RenItem::Panel,
          RenItem::Slots,
          RenItem::LowLatency})
        add_(item);
}

void HdStatusPanePlan::build_ini_() {
    add_(IniItem::List);
    add_(IniItem::Unreadable);
    for (std::size_t i = 0; i < svc::kMaxParseErrors; ++i)
        add_(IniItem::Error, PaneUnit{i});
    for (std::size_t i = 0; i < svc::kMaxIniFindings; ++i)
        add_(IniItem::Finding, PaneUnit{i});
    add_(IniItem::Dropped);
}

PageId HdStatusPanePlan::id() const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    return PageId::HdStatusPane;
}

std::string_view HdStatusPanePlan::title() const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    return status_pane_title(pane_);
}

std::span<const std::reference_wrapper<IRow>> HdStatusPanePlan::rows() const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    return refs_;
}

void HdStatusPanePlan::refresh(const SystemFacts& facts, const SessionFacts& session) {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    (void)facts;
    (void)session;
}

app::StatusDemand HdStatusPanePlan::status_demand() const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    return reads_status_port(pane_) ? app::StatusDemand::vitals() : app::StatusDemand{};
}

ConnectDemand HdStatusPanePlan::connect_demand() const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    return pane_ == StatusPane::NetworkStatus ? ConnectDemand::net_page() : ConnectDemand{};
}

Footnote HdStatusPanePlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    Footnote note{};
    for (std::size_t i = 0; i < refs_.size() && MenuMask::addresses(RowIndex::truncating(i)); ++i) {
        if (&refs_[i].get() != &focused)
            continue;
        const Line line = line_(entries_[i]);
        if (line.private_kind && privacy_mask_of(ctx_).masks(*line.private_kind))
            (void)note.help.assign(revealed_.test(i) ? kHideHelp : kRevealHelp);
        break;
    }
    return note;
}

bool HdStatusPanePlan::slot_shown(SlotId slot) const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    const std::optional<std::size_t> at = all_.subscript_of(slot);
    return at && visible_(entries_[*at]);
}

Row HdStatusPanePlan::slot_describe(SlotId slot) const {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    const std::optional<std::size_t> at = all_.subscript_of(slot);
    if (!at)
        return Row{};
    const Line line = line_(entries_[*at]);
    std::string value = line.value;
    if (line.private_kind)
        value = privacy_mask_of(ctx_).shown(
            *line.private_kind,
            value,
            MenuMask::addresses(RowIndex::truncating(*at)) && revealed_.test(*at)
        );
    Row row = connect_row(line.kind, line.label, value);
    row.value_icon = line.value_icon;
    return row;
}

Transition HdStatusPanePlan::slot_select(SlotId slot) {
    TASTY_SEAT_BODY(HdStatusPanePlan);
    const std::optional<std::size_t> at = all_.subscript_of(slot);
    if (!at || !MenuMask::addresses(RowIndex::truncating(*at)))
        return Transition{};
    const Line line = line_(entries_[*at]);
    if (line.private_kind && privacy_mask_of(ctx_).masks(*line.private_kind))
        revealed_.flip(*at);
    return Transition{};
}

infra::OptRef<const app::HostVitals> HdStatusPanePlan::vitals_() const {
    if (!ctx_.status_port)
        return {};
    const std::optional<app::HostVitals>& held = ctx_.status_port->vitals();
    if (!held)
        return {};
    return infra::OptRef<const app::HostVitals>{*held};
}

infra::OptRef<const NetView> HdStatusPanePlan::net_() const {
    if (!ctx_.connect)
        return {};
    const std::optional<NetView>& held = ctx_.connect->views().net;
    if (!held)
        return {};
    return infra::OptRef<const NetView>{*held};
}

bool HdStatusPanePlan::port_wired_() const {
    return ctx_.status_port.has_value();
}

const app::IniProblems* HdStatusPanePlan::ini_problems_() const {
    return ctx_.status_port ? ctx_.status_port->ini_problems() : nullptr;
}

std::string HdStatusPanePlan::unanswered_(bool may_arrive) const {
    return std::string{wait_.word(may_arrive)};
}

bool HdStatusPanePlan::visible_(const Entry& entry) const {
    const PaneUnit unit = entry.unit;
    if (const auto* item = std::get_if<NetItem>(&entry.item))
        return network_shown_(*item, unit);
    if (const auto* item = std::get_if<DrvItem>(&entry.item))
        return drives_shown_(*item, unit);
    if (const auto* item = std::get_if<SysItem>(&entry.item))
        return system_shown_(*item, unit);
    if (const auto* item = std::get_if<RenItem>(&entry.item))
        return renderer_shown_(*item);
    if (const auto* item = std::get_if<IniItem>(&entry.item))
        return ini_shown_(*item, unit);
    return true;
}

bool HdStatusPanePlan::network_shown_(NetItem item, PaneUnit unit) const {
    const infra::OptRef<const NetView> net = net_();
    switch (item) {
        case NetItem::Name:
            return true;
        case NetItem::None: {
            if (!net || !net->detail)
                return false;
            for (const auto& face : net->interfaces)
                if (face)
                    return false;
            return true;
        }
        case NetItem::Header:
        case NetItem::Link:
        case NetItem::Address:
        case NetItem::Ipv6:
        case NetItem::Ipv6More:
        case NetItem::Mac:
        case NetItem::Gateway:
        case NetItem::From:
        case NetItem::Lease: {
            if (!net || !net->detail || !infra::at_index(net->interfaces, unit))
                return false;
            const os::connect::NetIfFacts& face = *infra::at_index(net->interfaces, unit);
            if (item == NetItem::Ipv6More)
                return face.ipv6.back().has_value();
            if (item == NetItem::Lease)
                return face.source == os::connect::AddrSource::Dhcp && face.lease_left.has_value();
            return true;
        }
        case NetItem::Dns:
            return net && net->detail && infra::at_index(net->resolvers, unit).has_value();
    }
    return true;
}

bool HdStatusPanePlan::drives_shown_(DrvItem item, PaneUnit unit) const {
    const infra::OptRef<const app::HostVitals> held = vitals_();
    switch (item) {
        case DrvItem::Root:
        case DrvItem::Games:
            return true;
        case DrvItem::Fallback:
            return ctx_.sys.storage_sd_fallback;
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

bool HdStatusPanePlan::system_shown_(SysItem item, PaneUnit unit) const {
    if (item != SysItem::CpuLoad || unit == PaneUnit{})
        return true;
    const infra::OptRef<const app::HostVitals> held = vitals_();
    return held && infra::at_index(held->cpu_load, unit).has_value();
}

bool HdStatusPanePlan::renderer_shown_(RenItem item) const {
    if (item != RenItem::Failure)
        return true;
    const std::optional<app::hd::HdOsdStatus> none{};
    const std::optional<app::hd::HdOsdStatus>& osd = ctx_.status_port
        ? ctx_.status_port->osd_status()
        : none;
    return osd && osd->fail != app::hd::HdOsdStatus::Fail::None;
}

bool HdStatusPanePlan::ini_shown_(IniItem item, PaneUnit unit) const {
    const app::IniProblems* held = ini_problems_();
    switch (item) {
        case IniItem::List:
            return true;
        case IniItem::Unreadable:
            return held != nullptr && held->unreadable;
        case IniItem::Error:
            return held != nullptr && unit.below(held->log.count);
        case IniItem::Finding:
            return held != nullptr && unit.below(held->findings.kept().size());
        case IniItem::Dropped:
            return held != nullptr && held->findings.dropped != 0;
    }
    return true;
}

auto HdStatusPanePlan::line_(const Entry& entry) const -> Line {
    const PaneUnit unit = entry.unit;
    if (const auto* item = std::get_if<NetItem>(&entry.item))
        return network_line_(*item, unit);
    if (const auto* item = std::get_if<DrvItem>(&entry.item))
        return drives_line_(*item, unit);
    if (const auto* item = std::get_if<SysItem>(&entry.item))
        return system_line_(*item, unit);
    if (const auto* item = std::get_if<VidItem>(&entry.item))
        return video_line_(*item);
    if (const auto* item = std::get_if<SndItem>(&entry.item))
        return sound_line_(*item);
    if (const auto* item = std::get_if<IniItem>(&entry.item))
        return ini_line_(*item, unit);
    if (const auto* item = std::get_if<LnkItem>(&entry.item))
        return link_line_(*item);
    if (const auto* item = std::get_if<RenItem>(&entry.item))
        return renderer_line_(*item);
    return Line{};
}

auto HdStatusPanePlan::network_line_(NetItem item, PaneUnit unit) const -> Line {
    const infra::OptRef<const NetView> net = net_();
    const bool ready = net && net->detail;
    if (item == NetItem::Name) {
        std::string value = unanswered_(ctx_.connect.has_value());
        if (ready)
            value = net->host_name ? std::string{net->host_name->view()} : std::string{kUnknown};
        return Line{.label = "Name on the network", .value = std::move(value)};
    }
    if (item == NetItem::None)
        return Line{.label = "Interfaces", .value = "None found"};
    if (item == NetItem::Dns) {
        std::string label = "DNS";
        if (unit != PaneUnit{})
            label += " " + std::string{unit.number().view()};
        const bool held = ready && infra::at_index(net->resolvers, unit).has_value();
        return Line{
            .label = std::move(label),
            .value = held ? std::string{infra::at_index(net->resolvers, unit)->text().view()}
                          : std::string{kNone}
        };
    }
    if (!ready || !infra::at_index(net->interfaces, unit))
        return Line{};
    const os::connect::NetIfFacts& face = *infra::at_index(net->interfaces, unit);
    switch (item) {
        case NetItem::Header: {
            std::string label{face.name.view()};
            label += " (";
            label += net_kind_word(face.kind);
            label += ')';
            return Line{.kind = RowKind::Header, .label = std::move(label)};
        }
        case NetItem::Link: {
            std::string value = face.link_up ? "Up" : "Down";
            if (face.link_up && face.speed) {
                value += ", ";
                value += face.speed->text().view();
                value += kMbps;
            }
            return Line{.label = "Link", .value = std::move(value)};
        }
        case NetItem::Address: {
            Line line{.label = "Address", .value = std::string{kNone}};
            if (face.ipv4) {
                line.value = std::string{face.ipv4->text().view()};
                if (face.ipv4_prefix)
                    line.value += "/" + std::string{face.ipv4_prefix->text().view()};
                if (!face.ipv4->is_private())
                    line.private_kind = PrivateKind::GlobalAddress;
            }
            return line;
        }
        case NetItem::Ipv6:
        case NetItem::Ipv6More: {
            const bool more = item == NetItem::Ipv6More;
            const auto& addr = more ? face.ipv6.back() : face.ipv6.front();
            Line line{.label = more ? "IPv6 (2)" : "IPv6", .value = std::string{kNone}};
            if (addr) {
                line.value = std::string{addr->text().view()};
                if (is_global(*addr))
                    line.private_kind = PrivateKind::GlobalAddress;
            }
            return line;
        }
        case NetItem::Mac: {
            Line line{.label = "MAC", .value = std::string{kUnknown}};
            if (face.mac) {
                line.value = std::string{face.mac->text().view()};
                line.private_kind = PrivateKind::MacAddress;
            }
            return line;
        }
        case NetItem::Gateway:
            return Line{
                .label = "Gateway",
                .value = face.gateway ? std::string{face.gateway->text().view()}
                                      : std::string{kNone}
            };
        case NetItem::From:
            return Line{.label = "Address from", .value = std::string{source_word(face.source)}};
        case NetItem::Lease:
            return Line{
                .label = "Lease left",
                .value = face.lease_left ? status_span_text(*face.lease_left)
                                         : std::string{kUnknown}
            };
        case NetItem::Name:
        case NetItem::None:
        case NetItem::Dns:
            break;
    }
    return Line{};
}

auto HdStatusPanePlan::drives_line_(DrvItem item, PaneUnit unit) const -> Line {
    const infra::OptRef<const app::HostVitals> held = vitals_();
    const std::string waiting = unanswered_(port_wired_());
    const auto card_line = [&](std::string_view label, auto&& say) {
        if (!held)
            return Line{.label = std::string{label}, .value = waiting};
        if (!held->card)
            return Line{.label = std::string{label}, .value = unanswered_(false)};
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
                .value = ctx_.sys.storage_usb ? "USB drive" : "SD card",
                .value_icon = ctx_.sys.storage_usb ? IconId::UsbDrive : IconId::SdCard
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

auto HdStatusPanePlan::system_line_(SysItem item, PaneUnit unit) const -> Line {
    const infra::OptRef<const app::HostVitals> held = vitals_();
    const std::string waiting = unanswered_(port_wired_());
    switch (item) {
        case SysItem::Firmware:
            return Line{.label = "Firmware", .value = std::string{ctx_.sys.version.view()}};
        case SysItem::Board:
            return Line{
                .label = "Board",
                .value = ctx_.sys.board.empty() ? std::string{kUnknown}
                                                : std::string{ctx_.sys.board.view()}
            };
        case SysItem::Linux:
            return Line{.label = "Linux image", .value = std::string{ctx_.sys.os_version.view()}};
        case SysItem::Kernel:
            return Line{
                .label = "Kernel",
                .value = ctx_.sys.kernel_release.empty()
                    ? std::string{kUnknown}
                    : std::string{ctx_.sys.kernel_release.view()}
            };
        case SysItem::RealTime: {
            std::string_view word = kUnknown;
            if (ctx_.sys.kernel == KernelRt::PreemptRt)
                word = kYes;
            if (ctx_.sys.kernel == KernelRt::NotRt)
                word = kNo;

            const bool rt = ctx_.sys.kernel == KernelRt::PreemptRt;
            return Line{
                .label = "Real-time kernel",
                .value = std::string{word},
                .value_icon = rt ? IconId::RealTime : IconId::None
            };
        }
        case SysItem::Sdram: {
            const bool fitted = ctx_.status.sdram_cfg.intersects(proto::kSdramPresent);
            return Line{
                .label = "SDRAM module",
                .value = std::string{sdram_word(ctx_.status.sdram_cfg)},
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
            if (ctx_.status_port && ctx_.status_port->rss()) {
                value = format_free_space(*ctx_.status_port->rss(), FreeSpaceStyle::Hd);
                if (const std::optional<proto::FileSize> ceiling = ctx_.status_port->rss_ceiling())
                    value += std::string{kOf} + format_free_space(*ceiling, FreeSpaceStyle::Hd);
            }
            return Line{.label = "Firmware memory", .value = std::move(value)};
        }
    }
    return Line{};
}

auto HdStatusPanePlan::video_line_(VidItem item) const -> Line {
    const std::optional<app::VideoPumpStats> none{};
    const std::optional<app::VideoPumpStats>& stats = ctx_.status_port ? ctx_.status_port->video()
                                                                       : none;
    const std::string unavailable = unanswered_(false);
    switch (item) {
        case VidItem::Core:
            return Line{.label = "Core mode", .value = unavailable};
        case VidItem::Output: {
            if (!stats)
                return Line{.label = "Output mode", .value = unanswered_(port_wired_())};
            std::string value = "Preset";
            if (stats->last_mode_index == app::kVideoModeIndexNever)
                value = "Not set";
            if (stats->last_mode_index == app::kVideoModeIndexCustom)
                value = "Custom";
            if (stats->last_fpix_khz != 0)
                value += ", " + digits(stats->last_fpix_khz) + " kHz";
            return Line{.label = "Output mode", .value = std::move(value)};
        }
        case VidItem::Display:
            return Line{.label = "Display", .value = unavailable};
        case VidItem::Vrr:
            return Line{.label = "Variable refresh", .value = unavailable};
        case VidItem::Hdr:
            return Line{.label = "HDR", .value = unavailable};
        case VidItem::Range:
            return Line{.label = "Colour range", .value = unavailable};
        case VidItem::Direct:
            return Line{
                .label = "Direct video",
                .value = ctx_.filters ? std::string{ctx_.filters->direct_video() ? kOn : kOff}
                                      : unavailable
            };
        case VidItem::Filter: {
            using VFilter = app::VideoFilterDesk::VFilter;
            return Line{
                .label = "Filter",
                .value = ctx_.filters && ctx_.filters->available()
                    ? std::string{filter_file_value(ctx_.filters->slot_file(VFilter::Horz))}
                    : unavailable
            };
        }
        case VidItem::Transmitter:
            return Line{
                .label = "HDMI transmitter",
                .value = stats ? std::string{transmitter_word(*stats)} : unanswered_(port_wired_())
            };
    }
    return Line{};
}

auto HdStatusPanePlan::sound_line_(SndItem item) const -> Line {
    const std::string unavailable = unanswered_(false);
    if (item == SndItem::Rate) {
        const SettingAccess access{ctx_.settings, ctx_.clock, infra::OptRef<ConfirmLaunch>{}};
        std::string value = unavailable;
        if (access.port()) {
            const std::optional<svc::SettingNumber>
                rate = access.current(svc::SettingId::HdmiAudio96k).as_number();
            if (rate == kAudio96k)
                value = "96 kHz";
            if (rate == kAudio48k)
                value = "48 kHz";
        }
        return Line{.label = "Output rate", .value = std::move(value)};
    }
    if (!ctx_.audio) {
        const std::string_view label = item == SndItem::Volume ? "Volume"
            : item == SndItem::Core                            ? "Core volume"
            : item == SndItem::Mute                            ? "Mute"
                                                               : "Audio filter";
        return Line{.label = std::string{label}, .value = unavailable};
    }
    auto& model = ctx_.audio->model();
    switch (item) {
        case SndItem::Volume:
            return Line{
                .label = "Volume",
                .value = level_text(proto::Attenuation::of(model.volume_byte()))
            };
        case SndItem::Core:
            return Line{
                .label = "Core volume",
                .value = level_text(proto::Attenuation::of(model.core_volume_byte()))
            };
        case SndItem::Mute:
            return Line{.label = "Mute", .value = std::string{model.muted() ? kOn : kOff}};
        case SndItem::Filter: {
            std::string value = unavailable;
            if (ctx_.audio->filter_answered())
                value = model.filter_enable() == svc::AfilterEnable::On ? "Custom" : "Internal";
            return Line{.label = "Audio filter", .value = std::move(value)};
        }
        case SndItem::Rate:
            break;
    }
    return Line{};
}

auto HdStatusPanePlan::link_line_(LnkItem item) const -> Line {
    const std::optional<app::DiagCounters> none{};
    const std::optional<app::DiagCounters>& held = ctx_.status_port
        ? ctx_.status_port->link_counters()
        : none;
    const std::string waiting = unanswered_(port_wired_());
    const std::string unavailable = unanswered_(false);
    const auto counted = [&](std::string_view label, auto&& say) {
        return Line{.label = std::string{label}, .value = held ? say(*held) : waiting};
    };
    using Counters = app::DiagCounters;
    switch (item) {
        case LnkItem::State:
            return counted("Link", [](const Counters& c) { return link_word(c.link); });
        case LnkItem::StaleSteps:
            return counted("Stale owner steps", [](const Counters& c) {
                return digits(c.stale_owner_steps);
            });
        case LnkItem::StartDrops:
            return counted("Start answers lost", [](const Counters& c) {
                return digits(c.start_answer_drops);
            });
        case LnkItem::Abandons:
            return counted("Cores abandoned", [](const Counters& c) {
                return digits(c.core_abandons);
            });
        case LnkItem::RefusedEdges:
            return counted("Refused edges", [](const Counters& c) {
                return std::string{c.session_refused_edges.text().view()};
            });
        case LnkItem::RefusedSteps:
            return counted("Refused steps", [](const Counters& c) {
                return std::string{c.core_refused_steps.text().view()};
            });
        case LnkItem::BlockErrors:
            return counted("Block errors", [](const Counters& c) { return digits(c.blk_errors); });
        case LnkItem::BlockExpired:
            return counted("Block reads expired", [](const Counters& c) {
                return digits(c.blk_expired);
            });
        case LnkItem::StatusRefusals:
            return counted("Status replies refused", [](const Counters& c) {
                return digits(c.status_reply_refusals);
            });
        case LnkItem::OffLinkOps:
            return counted("Off-link ops refused", [](const Counters& c) {
                return std::string{c.off_link_op_refusals.text().view()};
            });
        case LnkItem::RoundTiming:
            return Line{.label = "Round timing", .value = unavailable};
        case LnkItem::RingDrops:
            return Line{.label = "Ring drops", .value = unavailable};
        case LnkItem::Deadlines:
            return Line{.label = "Deadline misses", .value = unavailable};
        case LnkItem::Heartbeat:
            return Line{.label = "Heartbeat stalls", .value = unavailable};
        case LnkItem::SlowRounds:
            return Line{.label = "Slow rounds", .value = unavailable};
    }
    return Line{};
}

auto HdStatusPanePlan::ini_line_(IniItem item, PaneUnit unit) const -> Line {
    const app::IniProblems* held = ini_problems_();
    if (held == nullptr)
        return Line{.label = "Problem list", .value = unanswered_(false)};
    switch (item) {
        case IniItem::Unreadable:
            return Line{.label = "The INI file could not be read", .value = "Defaults in use"};
        case IniItem::Error: {
            const svc::ParseError& error = infra::at_index(std::span{held->log.errors}, unit);
            return Line{
                .label = std::string{error.text.view()},
                .value = std::string{parse_kind_word(error.kind)}
            };
        }
        case IniItem::Finding: {
            const svc::IniFinding& found = infra::at_index(held->findings.rows, unit);
            std::string label = "Line " + line_text(found.line);
            if (!found.section.empty())
                label += ", [" + std::string{found.section.view()} + "]";
            label += ": ";
            label += finding_word(found.kind);
            const bool names_key = found.key != svc::SettingId::kCount;
            return Line{
                .label = std::move(label),
                .value = names_key ? std::string{svc::traits_of(found.key).ini_key} : std::string{}
            };
        }
        case IniItem::Dropped:
            return Line{
                .label = "More problems than fit here",
                .value = digits(held->findings.dropped) + " not shown"
            };
        case IniItem::List:
            break;
    }
    return Line{
        .label = "Problem list",
        .value = held->none() ? std::string{kNone} : std::string{held->total_text().view()}
    };
}

auto HdStatusPanePlan::renderer_line_(RenItem item) const -> Line {
    const std::optional<app::hd::HdOsdStatus> none{};
    const std::optional<app::hd::HdOsdStatus>& held = ctx_.status_port
        ? ctx_.status_port->osd_status()
        : none;
    const std::string waiting = unanswered_(port_wired_());
    const auto reported = [&](std::string_view label, auto&& say) {
        return Line{.label = std::string{label}, .value = held ? say(*held) : waiting};
    };
    using Status = app::hd::HdOsdStatus;
    switch (item) {
        case RenItem::State:
            return reported("State", [](const Status& s) {
                return std::string{state_word(s.state)};
            });
        case RenItem::Failure: {

            const bool unfit = held
                && app::hd::hd_fail_row(held->fail).sort == app::hd::HdFailClass::DoesNotFit;
            return reported(unfit ? "Note" : "Failure", [](const Status& s) {
                return std::string{fail_word(s.fail)};
            });
        }
        case RenItem::FrameRate:
            return reported("Frame rate", [](const Status& s) {
                return std::string{s.fps.text().view()} + " fps";
            });
        case RenItem::Skipped:
            return reported("Skipped frames", [](const Status& s) { return digits(s.skipped); });
        case RenItem::Render:
            return reported("Render time", [](const Status& s) {
                return timing_text(s.render_us);
            });
        case RenItem::Copy:
            return reported("Copy time", [](const Status& s) { return timing_text(s.copy_us); });
        case RenItem::Panel:
            return reported("Panel time", [](const Status& s) { return timing_text(s.panel_us); });
        case RenItem::Slots:
            return reported("Slots window", [](const Status& s) {
                return std::string{mapping_word(s.slots_map)};
            });
        case RenItem::LowLatency:
            return reported("Low latency", [](const Status& s) {
                return std::string{s.lowlat ? kOn : kOff};
            });
    }
    return Line{};
}

}
