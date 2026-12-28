// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/confirm_host.h"
#include "ui/hd_options_session.h"
#include "ui/hd_options_spec.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/hd_rows/hd_save_row.h"
#include "ui/option_help.h"
#include "ui/option_host.h"
#include "ui/placer.h"
#include "ui/row.h"
#include "ui/types.h"
#include "ui/value_sheet.h"

namespace mister::ui {

class IOptionsSurface;
class OptionItem;
struct ConfirmLaunch;

enum class OptionsPlanRow : std::uint8_t { Save, Reset, CoreVolume, Screenshot };

inline constexpr proto::FieldValue kFirstSheetValue{4};

class HdOptionsPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdOptionsPlan(
        IOptionsSurface& surface,
        const HdOptionsSpec& spec,
        const HdOptionsSession& session,
        IValueSheet& sheet
    );
    HdOptionsPlan(const HdOptionsPlan&) = delete;
    HdOptionsPlan& operator=(const HdOptionsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    RowCx row_cx() const override;

    Footnote footnote(const IRow& focused) const override;

    infra::Tally refusals() const noexcept override;

private:
    struct RowHelp {
        std::reference_wrapper<const IRow> row;
        std::string_view text;
    };

    class LabelledRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        LabelledRow(IRow& row, std::string label, std::optional<RowKey> key) noexcept
            : row_(row),
              label_(std::move(label)),
              key_(key) {}

        bool shown() const override;
        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx& cx) const override;
        Transition select(const RowCx& cx) override;
        Transition step(CycleDir dir, const RowCx& cx) override;

    private:
        IRow& row_;
        std::string label_;
        std::optional<RowKey> key_;
    };

    class SheetRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SheetRow(OptionItem& item, IValueSheet& sheet) noexcept : item_(item), sheet_(sheet) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx& cx) const override;
        Transition select(const RowCx& cx) override;
        Transition step(CycleDir dir, const RowCx& cx) override;

    private:
        OptionItem& item_;
        IValueSheet& sheet_;
    };

    class AckRow final : public IRow, public IConfirmHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        AckRow(OptionItem& item, ConfirmLaunch& confirm);
        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx& cx) const override;
        Transition select(const RowCx& cx) override;
        Transition step(CycleDir dir, const RowCx& cx) override;
        Transition on_confirm(RowIndex choice) override;
        Transition on_cancel() override;

    private:
        OptionItem& item_;
        ConfirmLaunch& confirm_;
        std::string label_;
    };

    class ScreenshotRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ScreenshotRow(HdOptionsPlan& plan) noexcept : plan_(plan) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdOptionsPlan& plan_;
    };

    class ResetAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ResetAction(HdOptionsPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdOptionsPlan& plan_;
    };

    class ReaderHost final : public IOptionHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ReaderHost(IOptionHost& page, const HdOptionsSession& session) noexcept
            : page_(page),
              session_(session) {}

        void refuse() override;
        proto::FieldValue field(proto::BitField bits) const override;
        void write_status(proto::BitField bits, proto::FieldValue value) override;
        void toggle(proto::BitField bits, bool ex) override;
        Transition open_browser(const OptionItem& row) override;
        PageId core_page(CorePage which) const override;
        Transition open_manual(std::string_view rel) override;

    private:
        IOptionHost& page_;
        const HdOptionsSession& session_;
    };

    struct Probed {
        Transition t{};
        bool refused = false;
        std::optional<CorePage> asked{};
    };

    [[nodiscard]] static Probed probe_(const OptionItem& it);

    [[nodiscard]] static bool acts_(const OptionItem& it);

    void quick_();

    void options_(bool root);

    void pushes_(const HdOptionsSpec& spec);

    void pinned_group_(bool root);

    [[nodiscard]] IRow& option_row_(OptionItem& it);

    void note_help_(const IRow& row, const OptionItem& it);
    [[nodiscard]] IRow& own_(std::unique_ptr<IRow> row);
    [[nodiscard]] IRow& header_(std::string_view text);
    [[nodiscard]] bool in_quick_block_(const OptionItem& it) const noexcept;
    [[nodiscard]] std::string core_name_() const;
    Transition take_screenshot_();
    Transition reset_yes_();

    IOptionsSurface& surface_;
    const HdOptionsSession& session_;

    mutable ReaderHost host_;
    IValueSheet& sheet_;
    Placer placer_;
    ResetAction reset_action_{*this};
    HdSaveRow save_;
    HdAskRow reset_;
    HdPushRow about_;
    HdPushRow overrides_;
    HdPushRow video_;
    HdPushRow sound_;
    HdPushRow serial_;
    HdPushRow load_config_;
    HdPushRow save_config_;
    ScreenshotRow screenshot_{*this};

    std::deque<std::string> texts_;
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<const OptionItem*> quick_items_;
    infra::OptRef<OptionItem> dip_{};
    std::vector<std::reference_wrapper<IRow>> refs_;
    std::vector<RowHelp> helps_;

    std::optional<StandardBits> standard_{};
    std::uint8_t pinned_ = 0;
    bool has_about_ = false;
    infra::Tally refusals_{};
};

}
