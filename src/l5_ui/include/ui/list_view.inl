// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::ui {

template <class T>
RowCount ListView<T>::page_step() const noexcept {

    if (height_.empty())
        return kOneRow;
    if (policy_.browse_expand && height_ > kOneRow)
        return height_ - kOneRow;
    return height_;
}

template <class T>
void ListView<T>::recentre() noexcept {
    view_ = Viewport::centre(
        view_.selected,
        ListWindow{.items = items_.size(), .height = height_},
        policy_,
        view_.first
    );
}

template <class T>
void ListView<T>::scroll_down() noexcept {
    if (view_.first.before() + height_ < items_.size())
        view_.first += kOneRow;
}

template <class T>
void ListView<T>::select(RowIndex i) noexcept {
    const RowCount n = items_.size();
    view_.selected = n.empty() ? RowIndex{} : (i >= row_after(n) ? last_row(n) : i);
    recentre();
}

template <class T>
template <class Pred>
bool ListView<T>::select_next(Pred&& pred, Wrap wrap) noexcept {
    const RowIndex end = row_after(items_.size());
    for (RowIndex i = view_.selected + kOneRow; i < end; i += kOneRow) {
        if (pred(items_[i])) {
            select(i);
            return true;
        }
    }
    if (wrap == Wrap::No)
        return false;
    for (const RowIndex i : rows(items_.size())) {
        if (pred(items_[i])) {
            select(i);
            return true;
        }
    }
    return false;
}

template <class T>
void ListView<T>::next() noexcept {
    if (items_.empty())
        return;
    const RowIndex last = last_row(items_.size());
    view_.selected = (view_.selected >= last) ? RowIndex{} : view_.selected + kOneRow;
    recentre();
}

template <class T>
void ListView<T>::prev() noexcept {
    if (items_.empty())
        return;
    if (view_.selected == RowIndex{}) {
        end();
        return;
    }
    view_.selected = view_.selected - kOneRow;
    recentre();
}

template <class T>
void ListView<T>::next_page() noexcept {
    next_page(page_step());
}

template <class T>
void ListView<T>::next_page(RowCount step) noexcept {
    if (items_.empty())
        return;
    const RowIndex last = last_row(items_.size());
    view_.selected = (last - view_.selected < step) ? last : view_.selected + step;
    recentre();
}

template <class T>
void ListView<T>::prev_page() noexcept {
    prev_page(page_step());
}

template <class T>
void ListView<T>::prev_page(RowCount step) noexcept {
    if (items_.empty())
        return;
    view_.selected = (view_.selected.before() < step) ? RowIndex{} : view_.selected - step;
    recentre();
}

template <class T>
void ListView<T>::home() noexcept {
    if (items_.empty())
        return;
    view_.selected = RowIndex{};
    recentre();
}

template <class T>
void ListView<T>::end() noexcept {
    if (items_.empty())
        return;
    view_.selected = last_row(items_.size());
    recentre();
}

}
