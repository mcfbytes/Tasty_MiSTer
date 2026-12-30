// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/confirm_body.h"

namespace mister::ui {

bool ConfirmBody::open_line(std::string_view text) noexcept {
    TASTY_SEAT_BODY(ConfirmBody);
    if (used_ >= kMaxLines)
        return false;
    (void)text_.append(text.substr(0, Line::kCapacity));
    ends_[row_after(used_)] = infra::ByteCount{text_.size()};
    used_ += kOneRow;
    return true;
}

bool ConfirmBody::extend(Piece piece) noexcept {
    TASTY_SEAT_BODY(ConfirmBody);
    if (used_.empty())
        return false;
    const RowIndex open = row_after(used_ - kOneRow);
    const std::size_t held = line(open).size();
    const std::string_view gap = held == 0 ? std::string_view{} : piece.join;
    if (held + gap.size() + piece.text.size() > Line::kCapacity)
        return false;
    (void)text_.append(gap);
    (void)text_.append(piece.text);
    ends_[open] = infra::ByteCount{text_.size()};
    return true;
}

std::string_view ConfirmBody::line(RowIndex at) const noexcept {
    TASTY_SEAT_BODY(ConfirmBody);
    if (at >= row_after(used_))
        return {};
    const std::string_view upto = text_.view().substr(0, ends_[at].size());
    return at == RowIndex{} ? upto : upto.substr(ends_[at - kOneRow].size());
}

}
