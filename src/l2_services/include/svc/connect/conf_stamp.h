// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/stat.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <type_traits>

#include "infra/seat.h"
#include "os/file_time.h"

namespace mister::svc::connect {

class WpaConfStore;

class ConfStamp {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] static constexpr ConfStamp absent() noexcept { return ConfStamp{}; }

    [[nodiscard]] constexpr bool present() const noexcept { return present_; }

    friend constexpr bool operator==(const ConfStamp& a, const ConfStamp& b) noexcept {
        return a.present_ == b.present_ && a.mtime_ == b.mtime_ && a.size_ == b.size_;
    }

private:
    friend class WpaConfStore;

    constexpr ConfStamp() noexcept = default;

    [[nodiscard]] static ConfStamp from_stat(const struct stat& st) noexcept {
        ConfStamp out;
        out.mtime_ = os::mtime_of(st);
        out.size_ = std::int64_t{st.st_size};
        out.present_ = true;
        return out;
    }

    std::chrono::sys_time<std::chrono::nanoseconds> mtime_{};
    std::int64_t size_ = 0;
    bool present_ = false;
    std::array<std::uint8_t, 7> pad_{};
};

static_assert(std::is_trivially_copyable_v<ConfStamp>);
static_assert(std::has_unique_object_representations_v<ConfStamp>);
static_assert(sizeof(ConfStamp) == 24);

}
