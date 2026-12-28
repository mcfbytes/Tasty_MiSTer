// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <variant>

#include "cores/ide/ide_task_file.h"
#include "cores/ide/ide_types.h"
#include "infra/byte_count.h"
#include "infra/message_sum.h"

namespace mister::cores::ide {

struct IdeSendBlock {

    struct Burst {
        infra::ByteCount bytes;
        friend constexpr bool operator==(Burst, Burst) = default;
    };

    struct Identify {
        IdeDriveSelect drive = IdeDriveSelect::Master;
        friend constexpr bool operator==(Identify, Identify) = default;
    };

    struct AtapiReply {
        IdeDriveSelect drive = IdeDriveSelect::Master;
        PacketWords words{};
        friend constexpr bool operator==(AtapiReply, AtapiReply) = default;
    };

    enum class Kind : std::uint8_t { Burst, Identify, AtapiReply, kCount };
    using Which = std::variant<Burst, Identify, AtapiReply>;
    static_assert(
        std::variant_size_v<Which> == infra::ordinal(Kind::kCount),
        "IdeSendBlock: one Kind name per arm"
    );
    template <Kind K, class T>
    static constexpr bool
        kArmIs = std::is_same_v<std::variant_alternative_t<infra::ordinal(K), Which>, T>;
    static_assert(
        kArmIs<Kind::Burst, Burst>
        && kArmIs<Kind::Identify, Identify>
        && kArmIs<Kind::AtapiReply, AtapiReply>
    );

    static constexpr infra::ByteCount kIdentifyBytes{512};

    Which which{Burst{}};

    [[nodiscard]] constexpr infra::ByteCount bytes() const noexcept {
        if (const auto* burst = std::get_if<Burst>(&which))
            return burst->bytes;
        if (const auto* reply = std::get_if<AtapiReply>(&which))
            return reply->words.bytes();
        return kIdentifyBytes;
    }

    friend constexpr bool operator==(const IdeSendBlock&, const IdeSendBlock&) = default;
};

struct IdeReceiveBlock {

    struct Burst {
        infra::ByteCount bytes;
        friend constexpr bool operator==(Burst, Burst) = default;
    };

    struct Packet {
        infra::ByteCount bytes{};
        friend constexpr bool operator==(Packet, Packet) = default;
    };

    enum class Kind : std::uint8_t { Burst, Packet, kCount };
    using Which = std::variant<Burst, Packet>;
    static_assert(
        std::variant_size_v<Which> == infra::ordinal(Kind::kCount),
        "IdeReceiveBlock: one Kind name per arm"
    );
    template <Kind K, class T>
    static constexpr bool
        kArmIs = std::is_same_v<std::variant_alternative_t<infra::ordinal(K), Which>, T>;
    static_assert(kArmIs<Kind::Burst, Burst> && kArmIs<Kind::Packet, Packet>);

    Which which{Burst{}};

    [[nodiscard]] constexpr infra::ByteCount bytes() const noexcept {
        if (const auto* packet = std::get_if<Packet>(&which))
            return packet->bytes;
        if (const auto* burst = std::get_if<Burst>(&which))
            return burst->bytes;
        return infra::ByteCount{};
    }

    friend constexpr bool operator==(const IdeReceiveBlock&, const IdeReceiveBlock&) = default;
};

class IIdeBlocks {
public:
    virtual ~IIdeBlocks() = default;

    [[nodiscard]] virtual std::span<const std::byte> bytes_of(
        const IdeSendBlock& block
    ) const noexcept = 0;
    [[nodiscard]] virtual std::span<std::byte> bytes_into(
        const IdeReceiveBlock& block
    ) noexcept = 0;

protected:
    IIdeBlocks() = default;
    IIdeBlocks(const IIdeBlocks&) = default;
    IIdeBlocks& operator=(const IIdeBlocks&) = default;
};

}
