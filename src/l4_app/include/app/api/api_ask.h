// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

#include "app/mgl_delay.h"
#include "app/path_text.h"
#include "app/shot_name.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::app::api {

struct ApiAsk {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint32_t {
        LoadCore,
        Launch,
        Reset,
        LoadFile,
        Mount,
        Unmount,
        OpenMenu,
        CloseMenu,
        Screenshot,
        SetVolume,
        MuteAudio,
        kCount,
    };

    struct LoadCore {
        static constexpr Kind kKind = Kind::LoadCore;
        PathText path{};
    };

    struct Launch {
        static constexpr Kind kKind = Kind::Launch;
        PathText core{};
        PathText path{};
        DelaySeconds delay_s{};
        proto::FileRowKind slot = proto::FileRowKind::File;
        proto::FileSlotDigit index{};
    };

    struct Reset {
        static constexpr Kind kKind = Kind::Reset;
        proto::BindGeneration gen{};
    };

    struct LoadFile {
        static constexpr Kind kKind = Kind::LoadFile;
        proto::BindGeneration gen{};
        proto::FileSlotDigit index{};
        std::byte pad_{};
        PathText path{};
    };

    struct Mount {
        static constexpr Kind kKind = Kind::Mount;
        proto::BindGeneration gen{};
        proto::IoIndex index{};
        std::byte pad_{};
        PathText path{};
    };

    struct Unmount {
        static constexpr Kind kKind = Kind::Unmount;
        proto::BindGeneration gen{};
        proto::IoIndex index{};
        std::byte pad_{};
    };

    struct OpenMenu {
        static constexpr Kind kKind = Kind::OpenMenu;
    };

    struct CloseMenu {
        static constexpr Kind kKind = Kind::CloseMenu;
    };

    struct Screenshot {
        static constexpr Kind kKind = Kind::Screenshot;
        ShotName name{};
        bool scaled = false;
        std::byte pad_{};
    };

    struct SetVolume {
        static constexpr Kind kKind = Kind::SetVolume;
        proto::Attenuation attenuation{};
    };

    struct MuteAudio {
        static constexpr Kind kKind = Kind::MuteAudio;
        bool on = false;
    };

    using Alternatives = std::tuple<
        LoadCore,
        Launch,
        Reset,
        LoadFile,
        Mount,
        Unmount,
        OpenMenu,
        CloseMenu,
        Screenshot,
        SetVolume,
        MuteAudio>;
    static constexpr std::size_t kStore = sizeof(Launch);

    Kind kind = Kind::LoadCore;
    alignas(Kind) std::array<std::byte, kStore> store{};
};

static_assert(infra::MessageSum<ApiAsk> && infra::alternatives_are_total<ApiAsk>());

}
