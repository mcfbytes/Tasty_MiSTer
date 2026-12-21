// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <type_traits>
#include <utility>

#include "infra/seat.h"

namespace mister::infra {

template <class T, std::size_t N>
class InplaceVector {
    TASTY_SEAT_EXEMPT(component);

public:
    using value_type = T;
    using size_type = std::size_t;
    using reference = T&;
    using const_reference = const T&;
    using pointer = T*;
    using const_pointer = const T*;
    using iterator = T*;
    using const_iterator = const T*;

    constexpr InplaceVector() noexcept = default;

    [[nodiscard]] static constexpr size_type capacity() noexcept { return N; }

    [[nodiscard]] static constexpr size_type max_size() noexcept { return N; }

    [[nodiscard]] constexpr size_type size() const noexcept { return size_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr T* data() noexcept { return items_.data(); }

    [[nodiscard]] constexpr const T* data() const noexcept { return items_.data(); }

    [[nodiscard]] constexpr iterator begin() noexcept { return items_.data(); }

    [[nodiscard]] constexpr const_iterator begin() const noexcept { return items_.data(); }

    [[nodiscard]] constexpr iterator end() noexcept { return items_.data() + size_; }

    [[nodiscard]] constexpr const_iterator end() const noexcept { return items_.data() + size_; }

    [[nodiscard]] constexpr T& operator[](size_type i) noexcept { return items_[i]; }

    [[nodiscard]] constexpr const T& operator[](size_type i) const noexcept { return items_[i]; }

    constexpr T& push_back(T value) noexcept {

        static_assert(
            std::is_nothrow_default_constructible_v<T> && std::is_nothrow_move_assignable_v<T>,
            "the storage is an array of T; a slot past size() holds a default T"
        );
        T& slot = items_[size_];
        slot = std::move(value);
        ++size_;
        return slot;
    }

    [[nodiscard]] constexpr T* try_push_back(T value) noexcept {
        if (size_ == N)
            return nullptr;
        return &push_back(std::move(value));
    }

    template <class... Args>
        requires std::constructible_from<T, Args...>
    [[nodiscard]] constexpr T* try_emplace_back(Args&&... args) noexcept {
        if (size_ == N)
            return nullptr;
        T made(std::forward<Args>(args)...);
        return &push_back(std::move(made));
    }

    constexpr void clear() noexcept { size_ = 0; }

    constexpr void pop_back() noexcept { --size_; }

    friend constexpr bool operator==(const InplaceVector& a, const InplaceVector& b) noexcept
        requires std::equality_comparable<T>
    {
        if (a.size_ != b.size_)
            return false;
        for (size_type i = 0; i < a.size_; ++i)
            if (!(a.items_[i] == b.items_[i]))
                return false;
        return true;
    }

private:
    std::array<T, N> items_{};
    size_type size_ = 0;
};

}
