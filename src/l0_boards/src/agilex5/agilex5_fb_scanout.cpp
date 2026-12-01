// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_fb_scanout.h"

#include "hal/board_profile.h"
#include "hal/fact_field.h"
#include "hal/reg_block.h"
#include "hal/types.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

using Reg = Layout::Reg;

FbScanout FbScanout::attach(hal::BlockView<Layout> block, os::IDelay& delay) noexcept {
    FbScanout s(delay);
    s.attached_.emplace(block);
    return s;
}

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

std::optional<FbScanout::Settings> FbScanout::Settings::of(const ScanoutMode& m) noexcept {
    const auto width = Layout::Width::of(m.mode.width);
    const auto height = Layout::Height::of(m.mode.height);
    const auto stride = width ? Layout::Stride::of(m.mode.line, *width) : std::nullopt;
    const auto base = Layout::Base::of(m.base);
    if (!width || !height || !stride || !base)
        return std::nullopt;
    return Settings{*base, *width, *height, *stride};
}

Ex<void> FbScanout::show(const ScanoutMode& m) {
    TASTY_SEAT_BODY(FbScanout);
    if (!view_.bound())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    const auto settings = Settings::of(m);
    if (!settings)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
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

    for (std::chrono::milliseconds waited{};; waited += Layout::kIdlePoll) {
        const hal::RegWord status = view_.word(Reg::Status);
        if (status.intersects(Layout::kStatusAccepted))
            return {};
        if (waited >= Layout::kIdleBound)
            return std::unexpected(status.refusal(Errc::timeout, ERR_SITE()));
        delay_.sleep_for(Layout::kIdlePoll);
    }
}

Ex<void> FbScanout::idle() {
    TASTY_SEAT_BODY(FbScanout);
    if (!view_.bound())
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    view_.store(Reg::Ctrl, Layout::kCtrlOff);
    for (std::chrono::milliseconds waited{};; waited += Layout::kIdlePoll) {
        if (view_.word(Reg::Status).intersects(Layout::kStatusIdle))
            return {};
        if (waited >= Layout::kIdleBound)
            break;
        delay_.sleep_for(Layout::kIdlePoll);
    }
    return std::unexpected(Error{Errc::timeout, ERR_SITE(), 0});
}

void FbScanout::leave() noexcept {
    view_ = hal::BlockView<Layout>{};
    lw_.reset();
}

}
