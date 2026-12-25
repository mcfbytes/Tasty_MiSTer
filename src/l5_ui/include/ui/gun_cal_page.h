// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "app/types.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/deadline.h"
#include "svc/input/abs_value.h"
#include "svc/input/gun_point.h"
#include "svc/types.h"
#include "ui/gun_cal_doc.h"
#include "ui/page.h"
#include "ui/types.h"

namespace mister::app::input {
struct CaptureFrame;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

class ControllerPort;

class GunCalPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        infra::OptRef<ControllerPort> port{};
        infra::OptRef<app::recents::UiWriteLane> writes{};
        std::string core;
        MenuMask opener{};
    };

    static constexpr std::chrono::milliseconds kBlink{300};

    enum class Edge : std::uint8_t { Top, Bottom, Left, Right, kCount };

    explicit GunCalPage(Spec spec);
    ~GunCalPage() override;
    GunCalPage(const GunCalPage&) = delete;
    GunCalPage& operator=(const GunCalPage&) = delete;

    PageId id() const override;
    void on_enter(PageContext& ctx) override;
    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;
    PageFacts facts() const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] Edge asked() const noexcept { return asked_; }

private:
    using Edges = std::array<svc::input::AbsValue, infra::ordinal(Edge::kCount)>;

    [[nodiscard]] bool take_(const app::input::CaptureFrame& frame);
    void press_();
    [[nodiscard]] bool save_(svc::KeyHash gun);
    void start_over_() noexcept;
    void release_guns_() noexcept;

    [[nodiscard]] svc::input::AbsValue shown_(Edge edge) const noexcept;
    [[nodiscard]] std::string field_(Edge edge) const;

    Spec spec_;
    std::optional<app::CaptureToken> token_{};
    Edge asked_ = Edge::Top;
    Edges taken_{};
    svc::input::GunPoint aim_{};

    std::optional<svc::KeyHash> pulling_{};
    bool lit_ = false;
    os::Deadline blink_at_ = os::Deadline::immediate();
    infra::Tally refusals_{};
};

}
