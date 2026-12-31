// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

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
#include "infra/xthread/park_wake.h"
#include "os/clock.h"
#include "os/deadline.h"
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
        xthread::WakeRef<SeatTag::HdOsd> wake;
        HpsFramebuffer& fb;
        const IOutputGeometry& output;
        const VideoStatsCell& stats;
        const os::IClock& clock;
        infra::OptRef<os::IVtMode> vt{};
        ConsoleCursor cursor = ConsoleCursor::Restored;
    };

    explicit HdOsdScreen(Wiring w) noexcept : w_(std::move(w)) {}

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

    void on_core_switch() noexcept;

    void release_console() noexcept;

private:
    friend struct HdOsdScreenTestAccess;

    enum class Phase : std::uint8_t { Closed, Open, Intends, Covers };

    struct SurfaceAsk {
        OutputSize out{};
        HdUnder under = HdUnder::FrontEnd;
        HdLook look{};
        friend constexpr bool operator==(const SurfaceAsk&, const SurfaceAsk&) = default;
    };

    struct Standing {
        HdLook look{};
        FrontEndBg bg{};
        FrontEndIdle idle{};
        svc::IniFileName ini_name{};
        std::optional<HdRenderKnobs> knobs{};
        friend bool operator==(const Standing&, const Standing&) = default;
    };

    struct Open {
        HdOsdShows shows = HdOsdShows::Menu;
        PageDescription page{};
        HdOsdStatus::Badge badge = HdOsdStatus::Badge::Unknown;
        HdStatusSlots slots{};
        friend bool operator==(const Open&, const Open&) = default;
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

    [[nodiscard]] bool raise_(const FbView& view) noexcept;
    void serve_reveal_() noexcept;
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

    std::optional<os::Deadline> reveal_at_{};

    Standing standing_{};
    Standing standing_sent_{};
    Open open_{};
    Open open_sent_{};
    HdSurface surface_{};
    HdEpoch epoch_{};
    infra::Tally applies_seen_{};
    OutputSize out_{};
    HdUnder under_ = HdUnder::FrontEnd;
    infra::Tally stale_drops_{};

    std::optional<os::VtNumber> guarded_vt_{};
    std::optional<os::VtNumber> hushed_vt_{};
    Phase phase_ = Phase::Closed;
    bool reraise_owed_ = false;
    bool drop_owed_ = false;
    bool curtain_due_ = false;

    std::optional<SurfaceAsk> refusal_{};
};

}
