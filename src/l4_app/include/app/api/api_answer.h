// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

#include "app/api/api_reason.h"
#include "app/shot_name.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"

namespace mister::app::api {

struct ApiAnswer {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint32_t { Done, Accepted, Loaded, Menu, Volume, Shot, Refused, kCount };

    struct Done {
        static constexpr Kind kKind = Kind::Done;
    };

    struct Accepted {
        static constexpr Kind kKind = Kind::Accepted;
    };

    struct Loaded {
        static constexpr Kind kKind = Kind::Loaded;
        proto::BindGeneration gen{};
    };

    struct Menu {
        static constexpr Kind kKind = Kind::Menu;
        infra::Tally depth{};
    };

    struct Volume {
        static constexpr Kind kKind = Kind::Volume;
        proto::Attenuation attenuation{};
        bool muted = false;
    };

    struct Shot {
        static constexpr Kind kKind = Kind::Shot;
        ShotName name{};
    };

    struct Refused {
        static constexpr Kind kKind = Kind::Refused;
        ApiReason reason = ApiReason::Internal;
        std::byte pad_{};
        Errc code = Errc::contract;
    };

    using Alternatives = std::tuple<Done, Accepted, Loaded, Menu, Volume, Shot, Refused>;
    static constexpr std::size_t kStore = sizeof(Shot);

    Kind kind = Kind::Done;
    alignas(Kind) std::array<std::byte, kStore> store{};

    [[nodiscard]] static ApiAnswer refused(Errc why) noexcept {
        return infra::make<ApiAnswer>(Refused{.reason = reason_of(why), .code = why});
    }
};

static_assert(infra::MessageSum<ApiAnswer> && infra::alternatives_are_total<ApiAnswer>());

}
