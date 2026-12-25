// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/core_resume.h"

#include <utility>

#include "ui/page.h"
#include "ui/page_stack.h"

namespace mister::ui {

void CoreResume::note(PageStack& stack) {
    TASTY_SEAT_BODY(CoreResume);
    if (!stack.any_takes_focus())
        return;
    std::optional<CorePlace> root;
    std::optional<CorePlace> last;
    const infra::OptRef<const Page> focus = std::as_const(stack).focus_top();
    bool on_top = false;
    stack.for_each_live([&](Page& page) {
        const infra::OptRef<ICorePage> core = page.core_page();
        if (!core)
            return;
        last = core->place();
        on_top = focus && &*focus == &page;
        if (last->is_root())
            root = last;
    });

    if (last && on_top && last->is_root()) {
        spot_.reset();
        return;
    }
    const bool from_itself = last ? last->resumes_from_itself
                                  : (spot_ && spot_->sub.resumes_from_itself);
    if (from_itself && !on_top) {
        spot_.reset();
        return;
    }
    if (last && !last->is_root())
        spot_ = Spot{.root = root.value_or(CorePlace{.page = last->page}), .sub = *last};
}

std::optional<CoreResume::Spot> CoreResume::under(PageId page) const noexcept {
    TASTY_SEAT_BODY(CoreResume);
    return spot_ && spot_->sub.page == page ? spot_ : std::nullopt;
}

}
