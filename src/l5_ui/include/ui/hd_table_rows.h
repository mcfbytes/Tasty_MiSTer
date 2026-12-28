// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/remembered_path.h"
#include "cores/option_row.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "ui/browser_host.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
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

class HdTableRows final : public IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        PageContext& ctx;
        infra::OptRef<const app::OptionTable> table;
        proto::SubmenuNo page;
        const BuildEnv& env;

        bool mt32_present;

        infra::OptRef<IRow> readout{};
    };

    explicit HdTableRows(const Spec& spec);
    ~HdTableRows() override;
    HdTableRows(const HdTableRows&) = delete;
    HdTableRows& operator=(const HdTableRows&) = delete;

    [[nodiscard]] std::span<const std::reference_wrapper<IRow>> rows() const noexcept {
        return refs_;
    }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;
    Transition on_eject() override;

private:
    class CycleRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        CycleRow(HdTableRows& owner, proto::OptionRowIndex index) noexcept
            : owner_(owner),
              index_(index) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        HdTableRows& owner_;
        proto::OptionRowIndex index_;
    };

    class FileRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        FileRow(HdTableRows& owner, proto::OptionRowIndex index) noexcept
            : owner_(owner),
              index_(index) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdTableRows& owner_;
        proto::OptionRowIndex index_;
    };

    class EjectRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        EjectRow(HdTableRows& owner, proto::OptionRowIndex index) noexcept
            : owner_(owner),
              index_(index) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdTableRows& owner_;
        proto::OptionRowIndex index_;
    };

    class JoySwapRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        JoySwapRow(HdTableRows& owner, proto::OptionRowIndex index) noexcept
            : owner_(owner),
              index_(index) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        void flip_();

        HdTableRows& owner_;
        proto::OptionRowIndex index_;
    };

    class PicturePlaceRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        PicturePlaceRow(HdTableRows& owner, proto::OptionRowIndex index) noexcept
            : owner_(owner),
              index_(index) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdTableRows& owner_;
        proto::OptionRowIndex index_;
    };

    class ActionRow final : public IRow, public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ActionRow(HdTableRows& owner, proto::OptionRowIndex index);
        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx& cx) const override;
        Transition select(const RowCx& cx) override;

        Transition on_yes() override;

    private:
        HdTableRows& owner_;
        proto::OptionRowIndex index_;
        HdAskRow ask_;
    };

    class RestartRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit RestartRow(HdTableRows& owner) noexcept : owner_(owner) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdTableRows& owner_;
    };

    void build_();

    void list_rows_(std::optional<std::size_t> last_gap);

    [[nodiscard]] std::unique_ptr<IRow> link_row_(const cores::OptionRow& d) const;

    [[nodiscard]] std::unique_ptr<IRow> host_row_(proto::OptionRowIndex index);
    void step_cycle_(proto::OptionRowIndex index, CycleDir dir);
    [[nodiscard]] std::string cycle_value_(proto::OptionRowIndex index) const;
    [[nodiscard]] proto::FieldValue drawn_choice_(proto::OptionRowIndex index) const;
    Transition open_browser_(proto::OptionRowIndex index);
    void ask_mount_(proto::IoIndex slot, std::string_view path);
    void ask_reset_(proto::ResetEdge edge);
    void ask_relink_(proto::FieldValue choice);

    [[nodiscard]] bool set_option_(proto::OptionRowIndex row, proto::FieldValue choice);
    template <class A>
    [[nodiscard]] bool push_op_(const A& op);

    PageContext& ctx_;
    infra::OptRef<const app::OptionTable> table_;
    proto::SubmenuNo page_;
    bool mt32_present_;
    infra::OptRef<IRow> readout_{};
    std::unique_ptr<IRow> readout_gap_{};
    proto::BindGeneration conf_gen_;
    std::string_view arc_[2]{};
    std::string core_dir_;
    app::RememberedStem file_stem_{};
    proto::IoIndex pending_slot_{};
    infra::OptRef<const cores::OptionRow::FileArm> pending_file_{};
    bool armed_ = false;
    infra::Tally refusals_{};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
