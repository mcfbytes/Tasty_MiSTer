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
    explicit BootcorePage(const PageView& at) noexcept;

    PageId id() const override;

    void on_enter(PageCall& at) override;

    PageFacts facts() const override;
    MenuMask mask(const PageView& at) const override;
    bool walk(PageWalk&, const PageView& at) const override;
    std::optional<proto::InfoWindow> info_window(const PageView& at) const override;

    Transition on_tick(PageCall& at) override;
    void render(OsdRenderer& out, const PageView& at) const override;
    bool describe(app::hd::PageDescription& out, const PageView& at) const override;

    Transition handle(const UiEvent& ev, PageCall& at) override;

private:
    using Line = infra::FixedStr<64, infra::StrFit::Clip>;

    void read_time_left_(PageCall& at) noexcept;

    [[nodiscard]] std::string_view name_(const PageView& at) const noexcept;

    [[nodiscard]] infra::Percent left_share_(const PageView& at) const noexcept;
    std::chrono::seconds left_;
    Line kind_line_{};
    Line name_line_{};
    proto::InfoWindow window_{};
};

[[nodiscard]] std::unique_ptr<Page> make_bootcore_page(const PageView& at);

}
