// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/hd_options_session.h"
#include "ui/hd_options_spec.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/hd_rows/hd_save_row.h"
#include "ui/option_help.h"
#include "ui/option_host.h"
#include "ui/placer.h"
#include "ui/types.h"

namespace mister::ui {

class OptionItem;
class OptionsModel;

enum class OptionsPlanRow : std::uint8_t { Save, Reset, CoreVolume, Screenshot };

inline constexpr proto::FieldValue kFirstSheetValue{4};

struct HdOptionsState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdOptionsState(const HdOptionsSession& session, const PageCall& at);
    HdOptionsState(const HdOptionsState&) = delete;
    HdOptionsState& operator=(const HdOptionsState&) = delete;

    class ItemRow : public IStateRow<HdOptionsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ItemRow(RowIndex item, std::optional<RowKey> key) noexcept : item_(item), key_(key) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const HdOptionsState& s,
            const RowView& cx
        ) const override;
        Transition select(HdOptionsState& s, const RowCx& cx) override;
        Transition step(HdOptionsState& s, CycleDir dir, const RowCx& cx) override;

    protected:
        RowIndex item_;

    private:
        std::optional<RowKey> key_;
    };

    class SheetRow final : public ItemRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        using ItemRow::ItemRow;
        Transition select(HdOptionsState& s, const RowCx& cx) override;
    };

    class AckRow final : public ItemRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        AckRow(RowIndex item, std::optional<RowKey> key, std::string label)
            : ItemRow(item, key),
              label_(std::move(label)) {}

        Transition select(HdOptionsState& s, const RowCx& cx) override;

    private:
        std::string label_;
    };

    class ScreenshotRow final : public IStateRow<HdOptionsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const HdOptionsState& s,
            const RowView& cx
        ) const override;
        Transition select(HdOptionsState& s, const RowCx& cx) override;
    };

    class ResetRow final : public IStateRow<HdOptionsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdOptionsState& s, const RowView& cx) const override;
        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(
            const HdOptionsState& s,
            const RowView& cx
        ) const override;
        Transition select(HdOptionsState& s, const RowCx& cx) override;
        std::optional<Transition> answer(
            HdOptionsState& s,
            const PopupAnswer& answer,
            PageCall& at
        ) override;
    };

    class RowHost final : public IOptionHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit RowHost(IOptionHost& page) noexcept : page_(page) {}

        void refuse() override;
        proto::FieldValue field(proto::BitField bits, const PageView& at) const override;
        void write_status(proto::BitField bits, proto::FieldValue value, PageCall& at) override;
        void toggle(proto::BitField bits, bool ex, PageCall& at) override;
        Transition open_browser(const OptionItem& row, PageCall& at) override;
        PageId core_page(CorePage which) const override;
        Transition open_manual(std::string_view rel, PageCall& at) override;

    private:
        IOptionHost& page_;
    };

    [[nodiscard]] std::string core_name_() const;
    Transition take_screenshot_(PageCall& at);
    Transition reset_yes_(PageCall& at);

    std::string title_;
    proto::BindGeneration conf_gen_;
    bool entered_;
    std::string core_;

    std::optional<StandardBits> standard_{};
    RowCount pinned_{};
    bool has_about_ = false;
    infra::Tally refusals_{};
    HdAskRow reset_;
};

class HdOptionsPlan final : public HdRowPlan<HdOptionsState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdOptionsPlan(const HdOptionsSpec& spec, const HdOptionsSession& session, PageCall& at);
    HdOptionsPlan(const HdOptionsPlan&) = delete;
    HdOptionsPlan& operator=(const HdOptionsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;

    infra::Tally refusals() const noexcept override;

    [[nodiscard]] AskId held_ask() const noexcept override;
    void hold_ask(AskId ask) noexcept override;

private:
    struct Build {
        const OptionsModel& model;
        Placer placer;
        std::vector<const OptionItem*> quick{};
        std::optional<RowIndex> dip{};
    };

    struct Probed {
        Transition t{};
        bool refused = false;
        std::optional<CorePage> asked{};
    };

    [[nodiscard]] static Probed probe_(const OptionItem& it, PageCall& at);

    [[nodiscard]] static bool acts_(const OptionItem& it, PageCall& at);

    void quick_(Build& build, PageCall& at);

    void options_(Build& build, bool root, PageCall& at);

    void pushes_(const Build& build, const HdOptionsSpec& spec, PageCall& at);

    void pinned_group_(bool root);

    void add_option_(RowIndex at_item, const OptionItem& it, PageCall& at);
};

}
