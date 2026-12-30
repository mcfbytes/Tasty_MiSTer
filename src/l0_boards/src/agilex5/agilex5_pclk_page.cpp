// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_pclk_page.h"

#include <utility>

#include "hal/reg_block.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

using Reg = PclkLayout::Reg;

std::optional<PclkPage> PclkPage::over(hal::ProvenLw lw) noexcept {
    const auto view = lw.block().view<PclkLayout>(0u);
    if (!view)
        return std::nullopt;
    if (view->word(Reg::Magic) != PclkLayout::kMagic)
        return std::nullopt;
    if (!view->word(Reg::Info).intersects(PclkLayout::kInfoGenlock))
        return std::nullopt;
    return PclkPage{std::move(lw), *view};
}

void PclkPage::choose(hal::RateMethod method) noexcept {
    TASTY_SEAT_BODY(PclkPage);
    view_.store(Reg::GenCtl, PclkLayout::control(method));
    stored_ = method;
}

hal::RegWord PclkPage::status() const noexcept {
    TASTY_SEAT_BODY(PclkPage);
    return view_.word(Reg::Status);
}

hal::RegWord PclkPage::gen_count() const noexcept {
    TASTY_SEAT_BODY(PclkPage);
    return view_.word(Reg::GenCount);
}

}
