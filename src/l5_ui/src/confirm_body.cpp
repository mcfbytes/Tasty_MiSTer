// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/confirm_body.h"

namespace mister::ui {

void ConfirmBody::clear() noexcept {
    TASTY_SEAT_BODY(ConfirmBody);
    text_.clear();
    lines_ = {};
    used_ = {};
}

bool ConfirmBody::open_line(std::string_view text) noexcept {
    TASTY_SEAT_BODY(ConfirmBody);
    if (used_ >= kMaxLines)
        return false;
    const std::string_view kept = text.substr(0, Line::kCapacity);
    const std::string_view start = text_.view().substr(text_.size());
    (void)text_.append(kept);
    lines_[row_after(used_)] = std::string_view{start.data(), kept.size()};
    used_ += kOneRow;
    return true;
}

bool ConfirmBody::extend(Piece piece) noexcept {
    TASTY_SEAT_BODY(ConfirmBody);
    if (used_.empty())
        return false;
    std::string_view& open = lines_[row_after(used_ - kOneRow)];
    const std::string_view gap = open.empty() ? std::string_view{} : piece.join;
    if (open.size() + gap.size() + piece.text.size() > Line::kCapacity)
        return false;
    (void)text_.append(gap);
    (void)text_.append(piece.text);
    open = std::string_view{open.data(), open.size() + gap.size() + piece.text.size()};
    return true;
}

std::span<const std::string_view> ConfirmBody::lines() const noexcept {
    TASTY_SEAT_BODY(ConfirmBody);
    return lines_.prefix(used_);
}

}
