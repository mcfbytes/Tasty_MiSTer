// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/uart_persist.h"
#include "app/uart_view.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/mt32_usb_rows.h"
#include "ui/speed_list.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdSerialState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdSerialState() = default;
    HdSerialState(const HdSerialState&) = delete;
    HdSerialState& operator=(const HdSerialState&) = delete;

    using SpeedPick = SpeedList::Pick;

    enum class Field : std::uint8_t {
        Connection,
        Link,
        MidiLink,
        Synth,
        Mt32Control,
        Mt32Synth,
        Mt32Rom,
        Mt32Font,
        Mt32Stereo,
        Mt32Reboot,
        UartSpeed,
        MidiSpeed,
        LinkSpeed,
        Save,
        Count,
    };

    class FieldRow final : public IStateRow<HdSerialState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit FieldRow(Field field) noexcept : field_(field) {}

        bool shown(const HdSerialState&, const RowView& cx) const override;
        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const HdSerialState&,
            const RowView& cx
        ) const override;
        Transition select(HdSerialState&, const RowCx& cx) override;
        Transition step(HdSerialState&, CycleDir dir, const RowCx& cx) override;

        [[nodiscard]] Field field() const noexcept { return field_; }

    private:
        Field field_;
    };

    struct Edit {
        app::UartPersist pair{};
        SpeedPick uart{};
        SpeedPick midi{};
        SpeedPick link{};
        friend constexpr bool operator==(const Edit&, const Edit&) = default;
    };

    enum class SaveState : std::uint8_t { Idle, Armed, Refused };

    [[nodiscard]] static Edit edit_of_(const app::UartView& view) noexcept;
    [[nodiscard]] static SpeedPick pick_of_(const Edit& e, Field f) noexcept;

    [[nodiscard]] bool capable_() const noexcept { return seen_ && seen_->capable(); }

    void adopt_(PageCall& at);
    [[nodiscard]] bool shown_(Field f, const PageView& at) const noexcept;
    [[nodiscard]] app::hd::PageDescription::Row describe_(Field f, const PageView& at) const;

    [[nodiscard]] static std::optional<Mt32UsbRows::Item> mt32_item_(Field f) noexcept;
    [[nodiscard]] app::hd::PageDescription::Row mt32_describe_(
        Mt32UsbRows::Item item,
        const PageView& at
    ) const;
    void step_(Field f, CycleDir dir, PageCall& at);
    Transition save_(PageCall& at);

    [[nodiscard]] SpeedList speeds_(Field f) const noexcept;
    [[nodiscard]] SpeedPick& pick_(Field f) noexcept;
    [[nodiscard]] bool mode_allowed_(app::UartMode m) const noexcept;
    [[nodiscard]] bool differs_(Field f) const noexcept;
    [[nodiscard]] app::hd::PageDescription::Row save_row_(const PageView& at) const;
    std::optional<app::UartView> seen_{};
    Edit bound_{};
    Edit edit_{};
    Edit saved_{};
    SaveState save_state_ = SaveState::Idle;
    infra::Tally armed_failures_{};
    infra::Tally refusals_{};
};

class HdSerialPlan final : public HdRowPlan<HdSerialState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdSerialPlan(const HdPlanInputs& in);
    HdSerialPlan(const HdSerialPlan&) = delete;
    HdSerialPlan& operator=(const HdSerialPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
    Transition on_tick(PageCall& at) override;
};

}
