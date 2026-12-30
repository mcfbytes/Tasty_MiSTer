// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/event_trace.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <utility>
#include <ctime>
#include <iterator>

#include "app/ui_request.h"
#include "infra/error.h"
#include "infra/ordinal_rows.h"
#include "infra/prelude.h"
#include "os/clock.h"
#include "os/timespec.h"

namespace mister::ui {

namespace {

constexpr std::size_t kEventFieldBytes = 96;

struct RequestName {
    app::UiRequest::Kind kind;
    const char* name;
};

constexpr auto kRequestNames = std::to_array<RequestName>({
    {app::UiRequest::Kind::LoadCore, "LoadCore"},
    {app::UiRequest::Kind::SaveConfig, "SaveConfig"},
    {app::UiRequest::Kind::SaveDips, "SaveDips"},
    {app::UiRequest::Kind::SaveCoreConfig, "SaveCoreConfig"},
    {app::UiRequest::Kind::LoadCoreConfig, "LoadCoreConfig"},
    {app::UiRequest::Kind::LoadFile, "LoadFile"},
    {app::UiRequest::Kind::MountImage, "MountImage"},
    {app::UiRequest::Kind::UnmountImage, "UnmountImage"},
    {app::UiRequest::Kind::ResetCore, "ResetCore"},
    {app::UiRequest::Kind::Reboot, "Reboot"},
    {app::UiRequest::Kind::LoadFileByDigit, "LoadFileByDigit"},
    {app::UiRequest::Kind::LoadRamImage, "LoadRamImage"},
    {app::UiRequest::Kind::SdramDetected, "SdramDetected"},
    {app::UiRequest::Kind::SwitchIni, "SwitchIni"},
    {app::UiRequest::Kind::SetIniKey, "SetIniKey"},
    {app::UiRequest::Kind::SetServiceSwitch, "SetServiceSwitch"},
    {app::UiRequest::Kind::SetTimeZone, "SetTimeZone"},
    {app::UiRequest::Kind::SetStorageDevice, "SetStorageDevice"},
    {app::UiRequest::Kind::ReadServices, "ReadServices"},
    {app::UiRequest::Kind::TrialSetting, "TrialSetting"},
    {app::UiRequest::Kind::TrialEnd, "TrialEnd"},
    {app::UiRequest::Kind::Rescue, "Rescue"},
    {app::UiRequest::Kind::ResetCoreDefaults, "ResetCoreDefaults"},
    {app::UiRequest::Kind::RunScript, "RunScript"},
    {app::UiRequest::Kind::StopScript, "StopScript"},
    {app::UiRequest::Kind::SetNicLink, "SetNicLink"},
    {app::UiRequest::Kind::SetUart, "SetUart"},
    {app::UiRequest::Kind::MglOptions, "MglOptions"},
    {app::UiRequest::Kind::CheckStorage, "CheckStorage"},
});
static_assert(
    infra::rows_are_ordinal(kRequestNames),
    "UiRequest::Kind changed: name it here at its ordinal"
);

const char* errc_text(Errc c) noexcept {
    return infra::errc_name(c).value_or("?").data();
}

const char* request_name(app::UiRequest::Kind k) noexcept {
    const std::size_t i = infra::ordinal(k);
    return i < std::size(kRequestNames) ? kRequestNames[i].name : "?";
}

std::int64_t monotonic_ns() noexcept {
    return os::since_boot(os::steady_now()).count();
}

}

bool EventTrace::admit_() noexcept {
    const std::int64_t now = monotonic_ns();
    constexpr std::int64_t kWindowNs = std::chrono::nanoseconds{std::chrono::seconds{1}}.count();
    if (now - window_start_ns_ >= kWindowNs) {
        window_start_ns_ = now;
        window_count_ = 0;
    }
    if (window_count_ >= kMaxPerSec) {
        suppressed_.add();
        return false;
    }
    ++window_count_;
    return true;
}

void EventTrace::write_(
    const char* name,
    const char* fields,
    app::Event::Kind k,
    const app::Event::Head& h
) noexcept {
    const bool main_lane = lane_ == SeatTag::Main && main_.has_value();
    const auto depth = static_cast<unsigned>(main_lane ? main_->depth() : rt_->depth());
    const auto lost = main_lane ? main_->losses().of(k) : rt_->losses().of(k);
    log_.appendf(
        "{\"t\":\"ev\",\"k\":\"%s\",%s"
        "\"site\":%u,\"tag\":%s,\"depth\":%u,\"lost\":%u,"
        "\"suppressed\":%s,\"seq\":%s}",
        name,
        fields,
        infra::line_of(h.site),
        h.tag.text().c_str(),
        depth,
        static_cast<unsigned>(lost),
        suppressed_.text().c_str(),
        seq_.text().c_str()
    );
    seq_ = seq_.next();
}

void EventTrace::record(const app::Event::CoreLoaded& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"type\":%u,\"mgl\":%u,\"fe\":%u,",
        static_cast<unsigned>(a.type),
        a.mgl_capable ? 1u : 0u,
        a.front_end ? 1u : 0u
    );
    write_("CoreLoaded", f, app::Event::CoreLoaded::kKind, h);
}

void EventTrace::record(const app::Event::SessionFailed& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"errc\":\"%s\",", errc_text(a.why));
    write_("SessionFailed", f, app::Event::SessionFailed::kKind, h);
}

void EventTrace::record(const app::Event::SdActivity& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"slot\":%s,", a.index.text().c_str());
    write_("SdActivity", f, app::Event::SdActivity::kKind, h);
}

void EventTrace::record(const app::Event::InfoRequest& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"id\":%u,", static_cast<unsigned>(a.id));
    write_("InfoRequest", f, app::Event::InfoRequest::kKind, h);
}

void EventTrace::record(const app::Event::ProgressUpdate& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"cur\":%u,\"max\":%u,",
        static_cast<unsigned>(a.progress.done),
        static_cast<unsigned>(a.progress.total)
    );
    write_("ProgressUpdate", f, app::Event::ProgressUpdate::kKind, h);
}

void EventTrace::record(const app::Event::RequestRefused& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"req\":\"%s\",\"errc\":\"%s\",",
        request_name(a.which),
        errc_text(a.why)
    );
    write_("RequestRefused", f, app::Event::RequestRefused::kKind, h);
}

void EventTrace::record(
    const app::Event::ConfStrOnlySession& a,
    const app::Event::Head& h
) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"cause\":%u,", static_cast<unsigned>(a.cause));
    write_("ConfStrOnlySession", f, app::Event::ConfStrOnlySession::kKind, h);
}

void EventTrace::record(const app::Event::SessionAdvisory& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"errc\":\"%s\",", errc_text(a.why));
    write_("SessionAdvisory", f, app::Event::SessionAdvisory::kKind, h);
}

void EventTrace::record(const app::Event::SessionEnded&, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    write_("SessionEnded", "\"errc\":null,", app::Event::SessionEnded::kKind, h);
}

void EventTrace::record(const app::Event::MountRefused& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"slot\":%s,\"reason\":%u,",
        a.slot.text().c_str(),
        unsigned{std::to_underlying(a.reason)}
    );
    write_("MountRefused", f, app::Event::MountRefused::kKind, h);
}

void EventTrace::record(const app::Event::RamImageDeclined& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"errc\":\"%s\",", errc_text(a.why));
    write_("RamImageDeclined", f, app::Event::RamImageDeclined::kKind, h);
}

void EventTrace::record(const app::Event::RequestDone& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"req\":\"%s\",", request_name(a.which));
    write_("RequestDone", f, app::Event::RequestDone::kKind, h);
}

void EventTrace::record(const app::Event::LoadForecast& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(f, sizeof f, "\"eta_ms\":%u,", static_cast<unsigned>(a.estimate.eta.count()));
    write_("LoadForecast", f, app::Event::LoadForecast::kKind, h);
}

void EventTrace::record(const app::Event::SettingWritten& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"id\":%u,\"verdict\":%u,",
        unsigned{std::to_underlying(a.id)},
        unsigned{std::to_underlying(a.verdict)}
    );
    write_("SettingWritten", f, app::Event::SettingWritten::kKind, h);
}

void EventTrace::record(const app::Event::HostEdited& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"edit\":%u,\"which\":%u,\"verdict\":%u,",
        unsigned{std::to_underlying(a.edit)},
        unsigned{std::to_underlying(a.which)},
        unsigned{std::to_underlying(a.verdict)}
    );
    write_("HostEdited", f, app::Event::HostEdited::kKind, h);
}

void EventTrace::record(const app::Event::TrialAnswered& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"id\":%u,\"answer\":%u,",
        unsigned{std::to_underlying(a.id)},
        unsigned{std::to_underlying(a.answer)}
    );
    write_("TrialAnswered", f, app::Event::TrialAnswered::kKind, h);
}

void EventTrace::record(const app::Event::RescueAnswered& a, const app::Event::Head& h) noexcept {
    if (!admit_())
        return;
    char f[kEventFieldBytes];
    std::snprintf(
        f,
        sizeof f,
        "\"act\":%u,\"verdict\":%u,",
        unsigned{std::to_underlying(a.act)},
        unsigned{std::to_underlying(a.verdict)}
    );
    write_("RescueAnswered", f, app::Event::RescueAnswered::kKind, h);
}

void EventTrace::record_misrouted() noexcept {
    if (!admit_())
        return;
    const bool main_lane = lane_ == SeatTag::Main && main_.has_value();
    log_.appendf(
        "{\"t\":\"ev\",\"k\":\"?\",\"depth\":%u,"
        "\"suppressed\":%s,\"seq\":%s}",
        static_cast<unsigned>(main_lane ? main_->depth() : rt_->depth()),
        suppressed_.text().c_str(),
        seq_.text().c_str()
    );
    seq_ = seq_.next();
}

}
