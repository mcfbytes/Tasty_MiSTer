// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/uart_binding.h"
#include "app/uart_persist.h"
#include "app/uart_view.h"
#include "cores/types.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdSerialPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdSerialPlan(const HdPlanInputs& in);
    HdSerialPlan(const HdSerialPlan&) = delete;
    HdSerialPlan& operator=(const HdSerialPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;
    Transition on_tick() override;

    struct SpeedCount {
        std::size_t v = 0;
        using affine_count = SpeedCount;
        friend constexpr auto operator<=>(SpeedCount, SpeedCount) = default;
    };

    struct SpeedPick {
        std::size_t v = 0;
        using affine_count = SpeedCount;
        using affine_index = SpeedPick;

        [[nodiscard]] constexpr SpeedPick stepped(CycleDir dir, SpeedCount n) const noexcept {
            return SpeedPick{dir == CycleDir::Next ? (v + 1) % n.v : (v + n.v - 1) % n.v};
        }

        friend constexpr auto operator<=>(SpeedPick, SpeedPick) = default;
    };

private:
    enum class Field : std::uint8_t {
        Connection,
        Link,
        MidiLink,
        Synth,
        UartSpeed,
        MidiSpeed,
        LinkSpeed,
        Save,
        Count,
    };

    class FieldRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        FieldRow(HdSerialPlan& plan, Field field) noexcept : plan_(plan), field_(field) {}

        bool shown() const override;
        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        HdSerialPlan& plan_;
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

    [[nodiscard]] static Edit edit_of_(const app::UartBinding& binding) noexcept;
    [[nodiscard]] static SpeedPick pick_of_(const Edit& e, Field f) noexcept;

    [[nodiscard]] bool capable_() const noexcept;

    void adopt_();
    [[nodiscard]] bool shown_(Field f) const noexcept;
    [[nodiscard]] app::hd::PageDescription::Row describe_(Field f) const;
    void step_(Field f, CycleDir dir);
    Transition save_();

    [[nodiscard]] std::span<const cores::BaudRate> speeds_(Field f) const noexcept;
    [[nodiscard]] SpeedPick& pick_(Field f) noexcept;
    [[nodiscard]] bool mode_allowed_(app::UartMode m) const noexcept;
    [[nodiscard]] bool differs_(Field f) const noexcept;
    [[nodiscard]] app::hd::PageDescription::Row save_row_() const;

    PageContext& ctx_;
    std::optional<app::UartView> seen_{};
    Edit bound_{};
    Edit edit_{};
    Edit saved_{};
    SaveState save_state_ = SaveState::Idle;
    std::uint32_t armed_failures_ = 0;
    infra::Tally refusals_{};
    std::vector<FieldRow> rows_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
