// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "app/hd/hd_window.h"
#include "app/hd/page_description.h"
#include "ui/page_row.h"
#include "ui/types.h"

namespace mister::ui {

struct PageWalk {
    app::hd::PageDescription& page;
    OsdRenderer::Arrow title_arrow = OsdRenderer::kArrowNone;

    explicit constexpr PageWalk(app::hd::PageDescription& target) noexcept : page(target) {}

    [[nodiscard]] constexpr RowCount count() const noexcept { return count_; }

    [[nodiscard]] constexpr std::span<const PageRow> rows() const noexcept {
        return std::span<const PageRow>{storage_.data(), count_.size()};
    }

    [[nodiscard]] bool push(const PageRow& row) noexcept {
        if (count_ >= kMaxPageRowCount)
            return false;
        storage_[count_.size()] = row;
        count_ += kOneRow;
        return true;
    }

    [[nodiscard]] app::hd::HdWindow window(RowIndex selected, RowCount total) noexcept;

    [[nodiscard]] RowCount copy_hd_rows() noexcept;

private:
    std::array<PageRow, kMaxPageRows> storage_{};
    RowCount count_{};
};

static_assert(sizeof(PageWalk) + sizeof(app::hd::PageDescription) <= 16u * 1024u);

}
