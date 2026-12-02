// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>

#include "hal/types.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::proto {

inline constexpr std::size_t kSavePieceBytes = 512;

inline constexpr std::size_t kSavePieceWords = kSavePieceBytes / 2u;

struct SaveAct {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint8_t { Done, Open, Read, Close, kCount };

    struct Done {
        static constexpr Kind kKind = Kind::Done;
        bool ok = false;
    };

    struct Open {
        static constexpr Kind kKind = Kind::Open;
        WideIoIndex index{};
    };

    struct Read {
        static constexpr Kind kKind = Kind::Read;
        std::uint16_t len = 0;
    };

    struct Close {
        static constexpr Kind kKind = Kind::Close;
    };

    static constexpr std::size_t kStore = sizeof(Open);
    static_assert(
        sizeof(Open) >= sizeof(Read) && sizeof(Open) >= sizeof(Done),
        "the store holds every alternative"
    );

    using Alternatives = std::tuple<Done, Open, Read, Close>;

    Kind kind = Kind::Done;
    std::array<std::byte, 1> pad_{};
    alignas(alignof(Open)) std::array<std::byte, kStore> store{};
};

static_assert(infra::MessageSum<SaveAct> && infra::alternatives_are_total<SaveAct>());
static_assert(std::is_trivially_copyable_v<SaveAct>);

[[nodiscard]] constexpr FioWordCount save_act_words(SaveAct::Open) noexcept {
    return FioWordCount{4};
}

[[nodiscard]] constexpr FioWordCount save_act_words(SaveAct::Read r, hal::Width w) noexcept {
    return FioWordCount{1u + static_cast<std::uint32_t>(hal::words(w, r.len))};
}

[[nodiscard]] constexpr FioWordCount save_act_words(SaveAct::Close) noexcept {
    return FioWordCount{2};
}

}
