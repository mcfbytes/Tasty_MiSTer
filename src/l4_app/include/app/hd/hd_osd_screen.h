// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "app/fb_tenancy.h"
#include "app/hd/hd_flip_slot.h"
#include "app/hd/hd_osd_ask.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_presence.h"
#include "app/hd/hd_status_slots.h"
#include "app/hd/hd_surface.h"
#include "app/hd_look.h"
#include "app/output_geometry.h"
#include "app/video_pump_stats.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "os/clock.h"
#include "os/vt_console.h"

namespace mister::app {
class HpsFramebuffer;
}

namespace mister::app::hd {

enum class ConsoleCursor : std::uint8_t { Restored, KeptHidden };

class HdOsdScreen {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        HdOsdAskCell& ask;
        const HdOsdStatusCell& status;
        HdFlipChannel& flips;
        xthread::WakeFlag& wake;
        HpsFramebuffer& fb;
        const IOutputGeometry& output;
        const VideoStatsCell& stats;
        const os::IClock& clock;
        infra::OptRef<os::IVtMode> vt{};
        ConsoleCursor cursor = ConsoleCursor::Restored;
    };

    explicit HdOsdScreen(const Wiring& w) noexcept : w_(w) {}

    HdOsdScreen(const HdOsdScreen&) = delete;
    HdOsdScreen& operator=(const HdOsdScreen&) = delete;

    void tick(
        infra::OptRef<const PageDescription> page,
        HdOsdStatus::Badge badge,
        HdStatusSlots slots = {},
        HdLook look = {},
        FrontEndBg bg = FrontEndBg::None,
        FrontEndIdle idle = FrontEndIdle::Awake,
        std::string_view ini_name = {},
        HdUnder under = HdUnder::FrontEnd
    ) noexcept;

    void set_render_knobs(HdRenderKnobs knobs) noexcept;
    [[nodiscard]] bool intends_hdmi() const noexcept;
    [[nodiscard]] bool covers_hdmi() const noexcept;

    [[nodiscard]] bool available() const noexcept;

    [[nodiscard]] HdPresence presence(const HdPresenceFacts& facts) const noexcept;

    void release_console() noexcept;
    [[nodiscard]] std::uint32_t stale_drops() const noexcept;

private:
    enum class Phase : std::uint8_t { Closed, Open, Intends, Covers };

    struct SurfaceAsk {
        OutputSize out{};
        HdUnder under = HdUnder::FrontEnd;
        HdLook look{};
        friend constexpr bool operator==(const SurfaceAsk&, const SurfaceAsk&) = default;
    };

    [[nodiscard]] bool owns_() const noexcept;

    [[nodiscard]] bool tenant_holds_() const noexcept;
    void close_() noexcept;
    void retry_drop_() noexcept;
    void publish_ask_(bool is_open) noexcept;
    [[nodiscard]] bool try_open_() noexcept;
    void on_applies_() noexcept;
    void take_jobs_() noexcept;
    void raise_job_(HdFlipChannel::Job job) noexcept;
    [[nodiscard]] bool reraise_() noexcept;
    void sync_console_() noexcept;
    void capture_console_() noexcept;
    void release_console_() noexcept;
    void refit_() noexcept;
    void hide_cursor_() noexcept;
    void show_cursor_() noexcept;

    [[nodiscard]] SurfaceAsk surface_ask_() const noexcept;
    [[nodiscard]] bool refused_() const noexcept;

    Wiring w_;
    HdOsdStatusCell::Reader status_seen_{};
    HdOsdStatus status_{};
    std::optional<HdFlipChannel::Job> shown_{};
    std::optional<HdFlipChannel::Job> owed_{};
    std::optional<FbLease> lease_{};
    PageDescription page_{};
    PageDescription page_sent_{};
    HdOsdStatus::Badge badge_ = HdOsdStatus::Badge::Unknown;
    HdOsdStatus::Badge badge_sent_ = HdOsdStatus::Badge::Unknown;
    HdStatusSlots slots_{};
    HdStatusSlots slots_sent_{};
    HdLook look_{};
    HdLook look_sent_{};

    HdOsdShows shows_ = HdOsdShows::Menu;
    HdOsdShows shows_sent_ = HdOsdShows::Menu;

    FrontEndBg bg_{};
    FrontEndBg bg_sent_{};
    FrontEndIdle idle_{};
    FrontEndIdle idle_sent_{};
    svc::IniFileName ini_name_{};
    svc::IniFileName ini_name_sent_{};

    std::optional<HdRenderKnobs> knobs_{};
    std::optional<HdRenderKnobs> knobs_sent_{};
    HdSurface surface_{};
    HdEpoch epoch_{};
    std::uint32_t applies_seen_ = 0;
    OutputSize out_{};
    HdUnder under_ = HdUnder::FrontEnd;
    std::uint32_t stale_drops_ = 0;

    std::optional<os::VtNumber> guarded_vt_{};
    std::optional<os::VtNumber> hushed_vt_{};
    Phase phase_ = Phase::Closed;
    bool reraise_owed_ = false;
    bool drop_owed_ = false;

    std::optional<SurfaceAsk> refusal_{};
};

}
