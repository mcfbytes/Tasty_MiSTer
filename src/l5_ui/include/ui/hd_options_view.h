// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/options_view.h"
#include "ui/placer.h"
#include "ui/value_sheet.h"
#include "svc/types.h"

namespace mister::cores {
struct FileSlot;
}

namespace mister::proto {
class ItemTable;
}

namespace mister::ui {

class CoreCellMirror;
class HdFocusMemory;
class HdListPage;
class IOptionsSurface;
class OptionItem;
class SavedBaseline;
struct CoreVerbs;
struct PageContext;

class HdOptionsView final : public IOptionsView, private IValueSheet {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        std::span<const cores::FileSlot> slots;
        const CoreVerbs& verbs;
        PlaceFacts facts;
        HdFocusMemory& memory;

        const SavedBaseline& baseline;

        bool offers_overrides = false;

        infra::OptRef<const CoreCellMirror> mirror{};

        infra::PathText manual{};
    };

    struct Entry {
        PageContext& ctx;
        std::string_view core;
        proto::BindGeneration conf_gen{};
    };

    struct Session {
        infra::OptRef<const proto::ItemTable> table{};
        infra::OptRef<PageContext> ctx{};
        std::string core;
        proto::BindGeneration conf_gen{};
    };

    HdOptionsView(IOptionsSurface& surface, const Spec& spec) noexcept;
    ~HdOptionsView() override;
    HdOptionsView(const HdOptionsView&) = delete;
    HdOptionsView& operator=(const HdOptionsView&) = delete;

    PageId id() const override;

    BuildEnv walk_env(const BuildEnv& env) const override;

    void on_model_rebuilt() override;

    void on_table(const proto::ItemTable& table) noexcept;

    void on_enter(const Entry& entry);

    bool walk(PageWalk& out) const override;

    Transition handle(const UiEvent& ev) override;
    MenuMask mask() const override;
    void set_selection(RowIndex i) override;
    RowIndex selection() const override;
    bool empty() const override;

    infra::Tally refusals() const noexcept override;

    [[nodiscard]] bool sheet_open() const noexcept { return parked_ != nullptr; }

private:
    void open_sheet(const OptionItem& item) override;
    void close_sheet() override;

    [[nodiscard]] std::unique_ptr<HdListPage> make_list_();

    void rebuild_();
    void retire_(std::unique_ptr<HdListPage> list);

    void bury_();

    void settle_();

    IOptionsSurface& surface_;
    Spec spec_;
    Session session_;
    std::unique_ptr<HdListPage> list_;

    std::unique_ptr<HdListPage> parked_;

    std::vector<std::unique_ptr<HdListPage>> retired_;
    infra::OptRef<const OptionItem> sheet_ask_{};
    bool sheet_done_ = false;
    infra::Tally retired_refusals_{};
};

}
