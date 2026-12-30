// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/hd_options_session.h"
#include "ui/hd_options_spec.h"
#include "ui/options_view.h"
#include "ui/placer.h"
#include "svc/types.h"

namespace mister::proto {
class ItemTable;
}

namespace mister::ui {

class HdListPage;
class IOptionsSurface;
struct PageCall;
struct PageView;
struct SheetMove;

class HdOptionsView final : public IOptionsView {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdOptionsView(const HdOptionsSpec& spec, IOptionsSurface& desk, PageCall& at);
    ~HdOptionsView() override;
    HdOptionsView(const HdOptionsView&) = delete;
    HdOptionsView& operator=(const HdOptionsView&) = delete;

    PageId id() const override;
    BuildEnv walk_env(const BuildEnv& env) const override;
    void on_model_rebuilt(IOptionsSurface& desk, PageCall& at) override;
    void on_table(const proto::ItemTable& table) noexcept override;
    void on_enter(const Entry& entry, IOptionsSurface& desk, PageCall& at) override;
    bool walk(PageWalk& out, const IOptionsSurface& desk, const PageView& at) const override;
    Transition handle(const UiEvent& ev, IOptionsSurface& desk, PageCall& at) override;
    std::optional<Transition> answer(
        const PopupAnswer& answer,
        IOptionsSurface& desk,
        PageCall& at
    ) override;
    MenuMask mask(const IOptionsSurface& desk, const PageView& at) const override;
    void set_selection(RowIndex i, IOptionsSurface& desk, PageCall& at) override;
    RowIndex selection() const override;
    bool empty(const IOptionsSurface& desk, const PageView& at) const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] bool sheet_open() const noexcept { return parked_ != nullptr; }

private:
    [[nodiscard]] std::unique_ptr<HdListPage> make_list_(IOptionsSurface& desk, PageCall& at);
    void rebuild_(IOptionsSurface& desk, PageCall& at);
    void drop_(std::unique_ptr<HdListPage>& list);

    void settle_(const SheetMove& move, const IOptionsSurface& desk, PageCall& at);

    HdOptionsSpec spec_;
    HdOptionsSession session_;
    std::unique_ptr<HdListPage> list_;
    std::unique_ptr<HdListPage> parked_;
    infra::Tally retired_refusals_{};
};

}
