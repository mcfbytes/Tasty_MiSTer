// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/remembered_path.h"
#include "cores/option_row.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "ui/arc_label.h"
#include "ui/browser_host.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_list.h"
#include "ui/hd_rows/state_row.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::app {
struct OptionTable;
}

namespace mister::cores {
struct OptionRow;
}

namespace mister::ui {

struct BuildEnv;
struct PageContext;

struct HdTableState final : public IBrowserHost, public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdTableState(const BuildEnv& env, PageCall& at);
    HdTableState(const HdTableState&) = delete;
    HdTableState& operator=(const HdTableState&) = delete;

    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;
    Transition on_eject(PageCall& at) override;

    class CycleRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit CycleRow(proto::OptionRowIndex index) noexcept : index_(index) {}

        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;
        Transition step(HdTableState& s, CycleDir dir, const RowCx& cx) override;

    private:
        proto::OptionRowIndex index_;
    };

    class FileRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit FileRow(proto::OptionRowIndex index) noexcept : index_(index) {}

        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;

    private:
        proto::OptionRowIndex index_;
    };

    class EjectRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit EjectRow(proto::OptionRowIndex index) noexcept : index_(index) {}

        bool shown(const HdTableState& s, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;

    private:
        proto::OptionRowIndex index_;
    };

    class JoySwapRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit JoySwapRow(proto::OptionRowIndex index) noexcept : index_(index) {}

        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;
        Transition step(HdTableState& s, CycleDir dir, const RowCx& cx) override;

    private:
        void flip_(HdTableState& s, PageCall& at);

        proto::OptionRowIndex index_;
    };

    class PicturePlaceRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit PicturePlaceRow(proto::OptionRowIndex index) noexcept : index_(index) {}

        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;

    private:
        proto::OptionRowIndex index_;
    };

    class ActionRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ActionRow(proto::OptionRowIndex index, const PageView& at);
        bool shown(const HdTableState& s, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;
        std::optional<Transition> answer(
            HdTableState& s,
            const PopupAnswer& answer,
            PageCall& at
        ) override;

    private:
        Transition on_yes_(HdTableState& s, PageCall& at) const;

        proto::OptionRowIndex index_;
        HdAskRow ask_;
    };

    class RestartRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdTableState& s, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;
    };

    class ReadoutRow final : public IStateRow<HdTableState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ReadoutRow(std::string_view label) noexcept : label_(label) {}

        app::hd::PageDescription::Row describe(
            const HdTableState& s,
            const RowView& cx
        ) const override;
        Transition select(HdTableState& s, const RowCx& cx) override;

    private:
        std::string_view label_;
    };

    void step_cycle_(proto::OptionRowIndex index, CycleDir dir, PageCall& at);
    [[nodiscard]] std::string cycle_value_(proto::OptionRowIndex index, const PageView& at) const;
    [[nodiscard]] proto::FieldValue drawn_choice_(
        proto::OptionRowIndex index,
        const PageView& at
    ) const;
    Transition open_browser_(proto::OptionRowIndex index, PageCall& at);
    void ask_mount_(proto::IoIndex slot, std::string_view path, PageCall& at);
    void ask_reset_(proto::ResetEdge edge, PageCall& at);
    void ask_relink_(proto::FieldValue choice, PageCall& at);

    [[nodiscard]] bool set_option_(
        proto::OptionRowIndex row,
        proto::FieldValue choice,
        PageCall& at
    );
    template <class A>
    [[nodiscard]] bool push_op_(const A& op, PageCall& at);
    proto::BindGeneration conf_gen_;
    ArcRatios arc_;
    std::string core_dir_;
    app::RememberedStem file_stem_{};
    proto::IoIndex pending_slot_{};
    infra::OptRef<const cores::OptionRow::FileArm> pending_file_{};
    bool armed_ = false;
    infra::Tally refusals_{};
    AskId browsing_{};

    decltype(app::hd::PageDescription::Row::value) readout_{};
};

class HdTableRows final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Readout {
        std::string_view label;
        std::string_view value;
    };

    struct Spec {
        std::optional<proto::SubmenuNo> page;
        const BuildEnv& env;

        bool mt32_present;
        std::optional<Readout> readout{};
    };

    HdTableRows(const Spec& spec, PageCall& at);
    HdTableRows(const HdTableRows&) = delete;
    HdTableRows& operator=(const HdTableRows&) = delete;

    [[nodiscard]] RowCount row_count() const noexcept { return list_.size(); }

    [[nodiscard]] bool row_shown(RowIndex i, const PageView& at) const;

    [[nodiscard]] std::optional<RowKey> row_key(RowIndex i) const { return list_.key(i); }

    [[nodiscard]] app::hd::PageDescription::Row row_describe(RowIndex i, const PageView& at) const;
    Transition row_select(RowIndex i, PageCall& at);
    Transition row_step(RowIndex i, CycleDir dir, PageCall& at);

    [[nodiscard]] std::optional<Transition> row_answer(const PopupAnswer& answer, PageCall& at);

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);
    void set_readout(std::string_view value) noexcept;

    [[nodiscard]] infra::Tally refusals() const noexcept { return state_.refusals_; }

private:
    std::optional<RowIndex> build_(PageCall& at);

    void close_list_(std::optional<RowIndex> last_gap, const std::optional<Readout>& readout);

    [[nodiscard]] std::unique_ptr<IRow> link_row_(
        const cores::OptionRow& d,
        const PageView& at
    ) const;

    [[nodiscard]] std::unique_ptr<IStateRow<HdTableState>> host_row_(
        proto::OptionRowIndex index,
        PageCall& at
    );
    std::optional<proto::SubmenuNo> page_;
    bool mt32_present_;
    HdTableState state_;
    HdRowList<HdTableState> list_{};
};

}
