// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "proto/info_window.h"
#include "ui/page.h"

namespace mister::ui {

class BootcoreCountdown;

class BootcorePage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit BootcorePage(const BootcoreCountdown& countdown) noexcept;

    PageId id() const override;

    void on_enter(PageContext& ctx) override;

    PageFacts facts() const override;
    MenuMask mask() const override;
    bool walk(PageWalk&) const override;
    std::optional<proto::InfoWindow> info_window() const override;

    Transition on_tick(PageContext& ctx) override;
    void render(OsdRenderer& out) const override;
    bool describe(app::hd::PageDescription& out) const override;

    Transition handle(const UiEvent& ev) override;

private:
    using Line = infra::FixedStr<64, infra::StrFit::Clip>;

    void read_time_left_(const PageContext& ctx) noexcept;

    [[nodiscard]] infra::Percent left_share_() const noexcept;

    const BootcoreCountdown& countdown_;
    std::string_view name_;
    std::chrono::seconds left_;
    Line kind_line_{};
    Line name_line_{};
    proto::InfoWindow window_{};
};

[[nodiscard]] std::unique_ptr<Page> make_bootcore_page(const BootcoreCountdown& countdown);

}
