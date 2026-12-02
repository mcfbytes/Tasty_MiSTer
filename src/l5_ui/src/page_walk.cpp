// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/page_walk.h"

#include <cstddef>
#include <cstdint>

#include "app/hd/hd_window.h"
#include "ui/page_row.h"

namespace mister::ui {

app::hd::HdWindow PageWalk::window(RowIndex selected, RowCount total) noexcept {
    const app::hd::HdWindow win = app::hd::hd_window(selected, total, page.first);
    page.first = win.start;
    page.total = total;
    return win;
}

RowCount PageWalk::copy_hd_rows() noexcept {
    RowCount n{};
    for (const PageRow& r : rows()) {
        if (!r.has_hd || r.legend)
            continue;
        if (n.size() >= app::hd::PageDescription::kMaxRows)
            break;
        page.rows[n.size()] = r.hd;
        n += kOneRow;
    }
    page.row_count = n;
    return n;
}

}
