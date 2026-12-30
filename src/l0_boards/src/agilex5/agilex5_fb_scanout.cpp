// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_fb_scanout.h"

#include "hal/board_profile.h"
#include "hal/boards_table.h"
#include "hal/fact_field.h"
#include "hal/reg_block.h"
#include "hal/types.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

using Reg = Layout::Reg;

static_assert(
    Layout::Width::kMax == hal::kDe25ScanoutLimits.max_width
        && Layout::Height::kMax == hal::kDe25ScanoutLimits.max_height
        && Layout::Stride::kGrid == hal::kDe25ScanoutLimits.stride_grid
        && Layout::Base::kGrid == hal::kDe25ScanoutLimits.base_align,
    "the DE25 row's ScanoutLimits must be the block's Layout"
);

Ex<void> FbScanout::enter(const hal::BoardProfile& row, const hal::FabricReachable& proof) {
    TASTY_SEAT_BODY(FbScanout);
    if (view_.bound())
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    if (attached_) {
        view_ = *attached_;
        return check_identity_();
    }
    const auto block = row.video.scanout.block();
    if (!block) {
        return std::unexpected(
            Error{
                Errc::unimplemented,
                ERR_SITE(),
                hal::fact_ordinal(hal::FactField::VideoScanoutBlock)
            }
        );
    }
    const auto at = block->resolve(
        ERR_SITE(),
        hal::fact_ordinal(hal::FactField::VideoScanoutBlock)
    );
    if (!at)
        return std::unexpected(at.error());
    auto lw = hal::map_proven_lw(
        row,
        proof,
        *at,
        hal::LwExtent::of_layout<Layout>(),
        hal::ProvenLw::Span::ThroughBlock
    );
    if (!lw)
        return std::unexpected(lw.error());
    lw_.emplace(std::move(*lw));
    const auto view = lw_->block().view<Layout>(0u);
    if (!view) {
        lw_.reset();
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    }
    view_ = *view;
    return check_identity_();
}

Ex<void> FbScanout::check_identity_() noexcept {
    const hal::RegWord magic = view_.word(Reg::Magic);
    const hal::RegWord version = view_.word(Reg::Version);
    if (magic == Layout::kMagic && Layout::version_supported(version))
        return {};
    leave();

    const hal::RegWord seen = magic == Layout::kMagic ? version : magic;
    return std::unexpected(seen.refusal(Errc::negotiation, ERR_SITE()));
}

std::optional<FbScanout::Settings> FbScanout::Settings::of(const hal::ScanoutMode& m) noexcept {
    const auto width = Layout::Width::of(m.mode.width);
    const auto height = Layout::Height::of(m.mode.height);
    const auto stride = width ? Layout::Stride::of(m.mode.line, *width) : std::nullopt;
    const auto base = Layout::Base::of(m.base);
    if (!width || !height || !stride || !base)
        return std::nullopt;
    return Settings{*base, *width, *height, *stride};
}

Ex<ShowTaken> FbScanout::show(const hal::ScanoutMode& m) {
    TASTY_SEAT_BODY(FbScanout);
    if (!view_.bound())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    const auto settings = Settings::of(m);
    if (!settings)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    shown_.reset();
    pending_.reset();
    for (const ShowStep step : kShowOrder) {
        switch (step) {
            case ShowStep::CtrlOff:
                view_.store(Reg::Ctrl, Layout::kCtrlOff);
                break;
            case ShowStep::BaseLo:
                view_.store(Reg::BaseLo, settings->base().lo());
                break;
            case ShowStep::BaseHi:
                view_.store(Reg::BaseHi, settings->base().hi());
                break;
            case ShowStep::Width:
                view_.store(Reg::Width, settings->width().word());
                break;
            case ShowStep::Height:
                view_.store(Reg::Height, settings->height().word());
                break;
            case ShowStep::Stride:
                view_.store(Reg::Stride, settings->stride().word());
                break;
            case ShowStep::CtrlOn:
                view_.store(Reg::Ctrl, Layout::kCtrlEnable);
                break;
        }
    }

    const Layout::ScanFrames stored_at = Layout::ScanFrames::of(view_.word(Reg::Status));
    for (std::chrono::milliseconds waited{};; waited += Layout::kIdlePoll) {
        const hal::RegWord status = view_.word(Reg::Status);
        if (!(Layout::ScanFrames::of(status) == stored_at)) {
            if (!status.intersects(Layout::kStatusAccepted))
                return std::unexpected(status.refusal(Errc::timeout, ERR_SITE()));
            shown_ = *settings;
            return ShowTaken::Accepted;
        }
        if (waited >= Layout::kIdleBound) {
            pending_ = Pending{.settings = *settings, .stored_at = stored_at};
            return ShowTaken::AtNextFrame;
        }
        delay_.sleep_for(Layout::kIdlePoll);
    }
}

Ex<Settled> FbScanout::settle() {
    TASTY_SEAT_BODY(FbScanout);
    if (!pending_ || !view_.bound())
        return Settled::Waiting;
    const hal::RegWord status = view_.word(Reg::Status);
    if (Layout::ScanFrames::of(status) == pending_->stored_at)
        return Settled::Waiting;
    const Settings judged = pending_->settings;
    pending_.reset();
    if (!status.intersects(Layout::kStatusAccepted))
        return std::unexpected(status.refusal(Errc::timeout, ERR_SITE()));
    shown_ = judged;
    return Settled::Accepted;
}

bool FbScanout::flips_to(const hal::ScanoutMode& m) const noexcept {
    const auto settings = Settings::of(m);
    return view_.bound() && shown_ && settings && shown_->same_geometry(*settings);
}

Ex<void> FbScanout::flip(os::PhysAddr base) {
    TASTY_SEAT_BODY(FbScanout);
    if (!view_.bound() || !shown_)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    const auto at = Layout::Base::of(base);
    if (!at)
        return std::unexpected(base.refusal(Errc::bad_format, ERR_SITE()));
    view_.store(Reg::BaseLo, at->lo());
    view_.store(Reg::BaseHi, at->hi());
    shown_ = shown_->at(*at);
    return {};
}

Ex<void> FbScanout::idle() {
    TASTY_SEAT_BODY(FbScanout);
    if (!view_.bound())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    shown_.reset();
    pending_.reset();
    view_.store(Reg::Ctrl, Layout::kCtrlOff);
    return wait_idle();
}

Ex<void> FbScanout::wait_idle() {
    TASTY_SEAT_BODY(FbScanout);
    if (!view_.bound())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    for (std::chrono::milliseconds waited{};; waited += Layout::kIdlePoll) {
        if (view_.word(Reg::Status).intersects(Layout::kStatusIdle))
            return {};
        if (waited >= Layout::kIdleBound)
            break;
        delay_.sleep_for(Layout::kIdlePoll);
    }
    return std::unexpected(Error{Errc::timeout, ERR_SITE(), 0});
}

Ex<void> FbScanout::blank() {
    TASTY_SEAT_BODY(FbScanout);
    if (!view_.bound())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    shown_.reset();
    pending_.reset();

    view_.store(Reg::Width, Layout::kNoWidth);
    view_.store(Reg::Ctrl, Layout::kCtrlEnable);
    const Layout::ScanFrames stored_at = Layout::ScanFrames::of(view_.word(Reg::Status));
    for (std::chrono::milliseconds waited{};; waited += Layout::kIdlePoll) {
        if (!(Layout::ScanFrames::of(view_.word(Reg::Status)) == stored_at))
            return {};
        if (waited >= Layout::kBlankBound)
            break;
        delay_.sleep_for(Layout::kIdlePoll);
    }
    return std::unexpected(Error{Errc::timeout, ERR_SITE(), 0});
}

void FbScanout::leave() noexcept {
    shown_.reset();
    pending_.reset();
    view_ = hal::BlockView<Layout>{};
    lw_.reset();
}

}
