// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "app/config_slot_cell.h"
#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "app/ui_request_ring.h"
#include "ui/config_slots_mode.h"
#include "ui/page.h"
#include "svc/types.h"

namespace mister::ui {

struct SlotChoice {
    std::optional<cores::ConfigSlot> slot{};

    [[nodiscard]] constexpr bool back() const noexcept { return !slot.has_value(); }

    friend constexpr bool operator==(const SlotChoice&, const SlotChoice&) = default;
};

class ConfigSlotsPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Mode = ConfigSlotsMode;

    ConfigSlotsPage(Mode mode, proto::BindGeneration drawn) noexcept : mode_(mode), drawn_(drawn) {}

    PageId id() const override {
        TASTY_SEAT_BODY(ConfigSlotsPage);
        return PageId::ConfigSlots;
    }

    Mode mode() const noexcept { return mode_; }

    void on_enter(PageCall& at) override;

    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    [[nodiscard]] std::string row_text(proto::OsdRow row, const PageView& at) const;
    [[nodiscard]] bool row_stippled(proto::OsdRow row, const PageView& at) const noexcept;

    MenuMask mask(const PageView&) const override {
        TASTY_SEAT_BODY(ConfigSlotsPage);
        return mask_;
    }

    void set_selection(RowIndex i, PageCall&) override {
        TASTY_SEAT_BODY(ConfigSlotsPage);
        sel_ = i;
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(ConfigSlotsPage);
        return sel_;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(ConfigSlotsPage);
        return refusals_;
    }

private:
    void ask_slot(cores::ConfigSlot slot, PageCall& at);
    [[nodiscard]] RowCount slot_count(const PageView& at) const noexcept;
    [[nodiscard]] bool selectable(cores::ConfigSlot slot, const PageView& at) const noexcept;

    [[nodiscard]] std::optional<cores::ConfigSlot> slot_at(
        proto::OsdRow row,
        const PageView& at
    ) const noexcept;

    [[nodiscard]] SlotChoice choice_of(RowIndex row, const PageView& at) const noexcept;
    Mode mode_;
    proto::BindGeneration drawn_;
    MenuMask mask_{};
    RowIndex sel_{};
    infra::Tally refusals_{};
};

}
