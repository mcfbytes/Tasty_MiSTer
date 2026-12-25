// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/list_view.h"

namespace mister::ui {

Viewport Viewport::centre(
    RowIndex selected,
    ListWindow window,
    ViewportPolicy p,
    RowIndex from
) noexcept {
    Viewport v{};
    if (window.items.empty() || window.height.empty())
        return v;

    const RowIndex sel = selected >= row_after(window.items) ? last_row(window.items) : selected;
    v.selected = sel;

    const RowCount max_first = infra::affine::saturating_sub(window.items, window.height);

    RowIndex first{};
    if (p.lookahead) {

        constexpr std::uint32_t kHalfDivisor = 2;
        const RowCount half = window.height / kHalfDivisor;
        first = (sel.before() > half) ? sel - half : RowIndex{};
    } else {

        if (sel < from) {
            first = sel;
        } else if (sel - from >= window.height) {
            first = sel - window.height + kOneRow;
        } else {
            first = from;
        }
    }

    if (first.before() > max_first)
        first = row_after(max_first);
    v.first = first;
    return v;
}

}
