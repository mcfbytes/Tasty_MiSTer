// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

#include "app/path_text.h"
#include "cores/load_choice.h"
#include "cores/servant_id.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::app::pcm {

struct CompanionBind {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint8_t {
        Attach,
        Bind,
        Opening,
        Withdrawn,
        Loaded,
        Unloaded,
        Mounted,
        kCount
    };

    struct Attach {
        static constexpr Kind kKind = Kind::Attach;
        cores::ServantId servant = cores::ServantId::None;
    };

    struct Bind {
        static constexpr Kind kKind = Kind::Bind;
        PathText stem{};
        proto::CompanionBindGen gen{};
        bool present = false;
        std::uint8_t pad_{};
    };

    struct Opening {
        static constexpr Kind kKind = Kind::Opening;
        proto::ActKey key{};
        proto::WideIoIndex index{};
        std::array<std::byte, 2> pad_{};
    };

    struct Withdrawn {
        static constexpr Kind kKind = Kind::Withdrawn;
        proto::ActKey key{};
        proto::WideIoIndex index{};
        std::array<std::byte, 2> pad_{};
    };

    struct Loaded {
        static constexpr Kind kKind = Kind::Loaded;
        proto::ActKey key{};
        PathText path{};
        proto::WideIoIndex index{};
        cores::LoadChoice choice{};
        std::byte pad_{};
    };

    struct Unloaded {
        static constexpr Kind kKind = Kind::Unloaded;
        proto::ActKey key{};
        proto::WideIoIndex index{};
        std::array<std::byte, 2> pad_{};
    };

    struct Mounted {
        static constexpr Kind kKind = Kind::Mounted;
        proto::ActKey key{};
        PathText path{};
        proto::IoIndex index{};
        std::array<std::byte, 3> pad_{};
    };

    static constexpr std::size_t kStore = std::max(
        {sizeof(Attach), sizeof(Bind), sizeof(Opening), sizeof(Loaded), sizeof(Mounted)}
    );

    using Alternatives = std::tuple<Attach, Bind, Opening, Withdrawn, Loaded, Unloaded, Mounted>;

    Kind kind = Kind::Attach;
    std::array<std::byte, 3> pad_{};
    alignas(alignof(Loaded)) std::array<std::byte, kStore> store{};
};

static_assert(infra::MessageSum<CompanionBind> && infra::alternatives_are_total<CompanionBind>());

}
