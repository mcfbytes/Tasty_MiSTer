// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "ui/build_env.h"
#include "ui/page_id.h"
#include "ui/transition.h"
#include "ui/types.h"
#include "svc/types.h"
#include "infra/tally.h"
#include "proto/types.h"

namespace mister::proto {
class ItemTable;
}

namespace mister::ui {

struct PageWalk;
struct PageCall;
struct PageView;
class IOptionsSurface;

struct UiEvent;
struct PopupAnswer;

class IOptionsView {
public:
    virtual ~IOptionsView() = default;

    [[nodiscard]] virtual PageId id() const = 0;

    [[nodiscard]] virtual BuildEnv walk_env(const BuildEnv& env) const = 0;

    virtual void on_table(const proto::ItemTable&) noexcept {}

    struct Entry {
        std::string_view core;
        proto::BindGeneration conf_gen{};
    };

    virtual void on_enter(const Entry&, IOptionsSurface&, PageCall&) {}

    virtual void on_model_rebuilt(IOptionsSurface& desk, PageCall& at) = 0;

    virtual bool walk(PageWalk& out, const IOptionsSurface& desk, const PageView& at) const = 0;
    virtual Transition handle(const UiEvent& ev, IOptionsSurface& desk, PageCall& at) = 0;

    [[nodiscard]] virtual std::optional<Transition> answer(
        const PopupAnswer&,
        IOptionsSurface&,
        PageCall&
    ) {
        return std::nullopt;
    }

    [[nodiscard]] virtual MenuMask mask(const IOptionsSurface& desk, const PageView& at) const = 0;
    virtual void set_selection(RowIndex i, IOptionsSurface& desk, PageCall& at) = 0;
    [[nodiscard]] virtual RowIndex selection() const = 0;

    [[nodiscard]] virtual bool empty(const IOptionsSurface& desk, const PageView& at) const = 0;

    [[nodiscard]] virtual infra::Tally refusals() const noexcept { return infra::Tally{}; }

protected:
    IOptionsView() = default;
    IOptionsView(const IOptionsView&) = default;
    IOptionsView& operator=(const IOptionsView&) = default;
};

}
