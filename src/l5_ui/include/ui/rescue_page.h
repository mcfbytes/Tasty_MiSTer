// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/trial.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/page.h"

namespace mister::app {
class UiRequestRing;
}

namespace mister::os {
class IClock;
}

namespace mister::ui {

class SettingsPort;
struct SystemFacts;
struct SessionFacts;

class RescuePage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Row : std::uint8_t {
        Keep,
        RestorePrevious,
        GoBack,
        SettingsProfile,
        PairBluetooth,
        HdMenuOff,
        Reboot,
        kCount,
    };

    RescuePage() = default;

    PageId id() const override {
        TASTY_SEAT_BODY(RescuePage);
        return PageId::Rescue;
    }

    void on_enter(PageCall& at) override;

    void on_facts(PageCall& at) override;

    PageFacts facts() const override;
    MenuMask mask(const PageView& at) const override;
    bool walk(PageWalk& out, const PageView& at) const override;
    void render(OsdRenderer& out, const PageView& at) const override;

    bool describe(app::hd::PageDescription& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    void set_selection(RowIndex index, PageCall& at) override;
    RowIndex selection() const override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(RescuePage);
        return refusals_;
    }

    [[nodiscard]] std::string_view verdict_line(const PageView& at) const noexcept;

private:
    [[nodiscard]] bool shown_(Row row) const noexcept;

    [[nodiscard]] std::optional<proto::OsdRow> osd_row_of_(Row row) const noexcept;
    [[nodiscard]] Transition act_(Row row, PageCall& at);

    [[nodiscard]] bool ask_(app::RescueAct act, PageCall& at) noexcept;
    void turn_hd_off_(PageCall& at);
    void ask_reboot_(PageCall& at);
    Row focus_ = Row::Keep;
    bool restore_shown_ = false;
    bool unsent_ = false;
    infra::Tally refusals_{};
};

std::unique_ptr<Page> make_rescue_page();

}
