// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>

#include "infra/opt_ref.h"
#include "infra/seat.h"

namespace mister::infra {

template <class T, std::size_t N>
class FixedRing {
    TASTY_SEAT_EXEMPT(component);
    static_assert(N > 0 && N <= std::numeric_limits<std::uint16_t>::max());
    static_assert(std::is_trivially_copyable_v<T>);

    using Index = std::
        conditional_t<(N <= std::numeric_limits<std::uint8_t>::max()), std::uint8_t, std::uint16_t>;

public:
    bool push(const T& value) noexcept {
        if (count_ >= N)
            return false;
        slots_[tail_] = value;
        tail_ = static_cast<Index>((tail_ + 1u) % N);
        ++count_;
        return true;
    }

    void push_newest(const T& value) noexcept {
        if (full())
            (void)pop();
        (void)push(value);
    }

    template <std::predicate<const T&> Wanted>
    [[nodiscard]] OptRef<T> oldest_where(Wanted wanted) noexcept {
        return oldest_in_(slots_, wanted);
    }

    template <std::predicate<const T&> Wanted>
    [[nodiscard]] OptRef<const T> oldest_where(Wanted wanted) const noexcept {
        return oldest_in_(slots_, wanted);
    }

    [[nodiscard]] T& front() noexcept { return slots_[head_]; }

    [[nodiscard]] const T& front() const noexcept { return slots_[head_]; }

    [[nodiscard]] std::optional<T> pop() noexcept {
        if (count_ == 0)
            return std::nullopt;
        std::optional<T> out{slots_[head_]};
        head_ = static_cast<Index>((head_ + 1u) % N);
        --count_;
        return out;
    }

    void clear() noexcept { head_ = tail_ = count_ = 0; }

    [[nodiscard]] std::size_t size() const noexcept { return count_; }

    [[nodiscard]] bool empty() const noexcept { return count_ == 0; }

    [[nodiscard]] bool full() const noexcept { return count_ == N; }

    static constexpr std::size_t capacity() noexcept { return N; }

private:
    template <class Slots, class Wanted>
    [[nodiscard]] auto oldest_in_(Slots& slots, Wanted& wanted) const noexcept {
        OptRef<std::remove_reference_t<decltype(slots[head_])>> found{};
        for (std::size_t n = 0; n < count_ && !found; ++n) {
            auto& value = slots[(head_ + n) % N];
            if (wanted(value))
                found = decltype(found){value};
        }
        return found;
    }

    std::array<T, N> slots_{};
    Index head_ = 0, tail_ = 0, count_ = 0;
};

}
