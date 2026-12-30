// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <variant>

#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "proto/block_geometry.h"
#include "proto/block_server.h"
#include "proto/window_geometry.h"
#include "proto/types.h"

namespace mister::proto {

enum class SlotServer : std::uint8_t { Session, CoreBlock, CoreDescriptor, CoreWindow, kCount };

class BlockBacking {
public:
    struct Session {
        infra::OptRef<IImageSource> source;
    };

    struct CoreBlock {
        infra::OptRef<IBlockServer> server;
    };

    struct CoreDescriptor {
        infra::OptRef<IImageSource> descriptor;
    };

    struct CoreWindow {
        infra::OptRef<const IWindowGeometry> geometry;
        infra::OptRef<IImageSource> source;
    };

    using Served = std::variant<Session, CoreBlock, CoreDescriptor, CoreWindow>;

    static_assert(
        std::variant_size_v<Served> == static_cast<std::size_t>(SlotServer::kCount),
        "BlockBacking: one SlotServer name per arm"
    );
    template <SlotServer K, class T>
    static constexpr bool
        kArmIs = std::is_same_v<std::variant_alternative_t<static_cast<std::size_t>(K), Served>, T>;
    static_assert(
        kArmIs<SlotServer::Session, Session>
        && kArmIs<SlotServer::CoreBlock, CoreBlock>
        && kArmIs<SlotServer::CoreDescriptor, CoreDescriptor>
        && kArmIs<SlotServer::CoreWindow, CoreWindow>
    );

    constexpr BlockBacking() noexcept = default;

    [[nodiscard]] static constexpr BlockBacking session(
        infra::OptRef<IImageSource> session_source
    ) noexcept {
        return BlockBacking{Session{session_source}};
    }

    [[nodiscard]] static constexpr BlockBacking core_block(
        infra::OptRef<IBlockServer> bytes
    ) noexcept {
        return BlockBacking{CoreBlock{bytes}};
    }

    [[nodiscard]] static constexpr BlockBacking core_descriptor(
        infra::OptRef<IImageSource> descriptor
    ) noexcept {
        return BlockBacking{CoreDescriptor{descriptor}};
    }

    [[nodiscard]] static constexpr BlockBacking core_window(
        infra::OptRef<const IWindowGeometry> geometry,
        infra::OptRef<IImageSource> session_source
    ) noexcept {
        return BlockBacking{CoreWindow{geometry, session_source}};
    }

    [[nodiscard]] constexpr SlotServer kind() const noexcept {
        return static_cast<SlotServer>(served_.index());
    }

    [[nodiscard]] constexpr infra::OptRef<IImageSource> source() const noexcept {
        if (const auto* b = std::get_if<CoreBlock>(&served_))
            return b->server ? infra::OptRef<IImageSource>{*b->server}
                             : infra::OptRef<IImageSource>{};
        if (const auto* d = std::get_if<CoreDescriptor>(&served_))
            return d->descriptor;
        if (const auto* w = std::get_if<CoreWindow>(&served_))
            return w->source;
        if (const auto* s = std::get_if<Session>(&served_))
            return s->source;
        return {};
    }

    [[nodiscard]] constexpr infra::OptRef<IBlockServer> server() const noexcept {
        if (const auto* b = std::get_if<CoreBlock>(&served_))
            return b->server;
        return {};
    }

    [[nodiscard]] constexpr infra::OptRef<const IWindowGeometry> window() const noexcept {
        if (const auto* w = std::get_if<CoreWindow>(&served_))
            return w->geometry;
        return {};
    }

private:
    explicit constexpr BlockBacking(Served served) noexcept : served_(served) {}

    Served served_{Session{}};
};

using SlotServers = infra::IndexedArray<SlotServer, kBlockSlots, SlotIndex>;

[[nodiscard]] inline SlotServer slot_server_of(
    const SlotServers& servers,
    SlotIndex slot
) noexcept {
    return slot.v < kBlockSlots ? servers[slot] : SlotServer::Session;
}

}
