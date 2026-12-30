// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/types.h"
#include "ui/page_id.h"
#include "ui/types.h"

namespace mister::ui {

struct PageCall;
struct PageView;

struct CorePlace {
    PageId page = PageId::None;
    proto::SubmenuNo submenu{};
    RowIndex row{};

    bool owes_reset = false;

    bool resumes_from_itself = false;

    [[nodiscard]] constexpr bool is_root() const noexcept { return submenu == proto::kRootSubmenu; }

    friend constexpr bool operator==(const CorePlace&, const CorePlace&) = default;
};

class ICorePage {
public:
    virtual ~ICorePage() = default;
    [[nodiscard]] virtual CorePlace place() const = 0;

    virtual void take_up(const CorePlace& p, PageCall& at) = 0;

    [[nodiscard]] virtual bool empty(const PageView& at) const = 0;

protected:
    ICorePage() = default;
    ICorePage(const ICorePage&) = default;
    ICorePage& operator=(const ICorePage&) = default;
};

}
