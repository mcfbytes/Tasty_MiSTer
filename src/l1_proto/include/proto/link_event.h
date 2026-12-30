// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "hal/lw_presence.h"
#include "hal/ocram_presence.h"
#include "infra/prelude.h"
#include "hal/types.h"
#include "infra/xthread/spsc_ring.h"
#include "proto/ps2_control_word.h"
#include "proto/save_kind.h"
#include "proto/types.h"
#include "proto/user_io/poll_shape.h"
#include "proto/window_fails.h"

namespace mister::proto {

struct LinkEvent {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint8_t {
        ReadyEdge,
        ButtonLevel,
        BlockRequest,
        ConfStr,
        SaveBytes,
        Ps2Control,
        CoreMade,
        IdentityMatched,
        IdentityMismatch,
        OsdMask,
        Ps2ControlEnded,
        StartRefused,
        RebootQuiesced,
        PolledWord,
        FrameReply,
        KeyboardLeds,
        PolledFrame,
        kCount,
    };
    static constexpr std::size_t kStore = 12;

    struct ReadyEdge {
        static constexpr Kind kKind = Kind::ReadyEdge;
        bool ready = false;
    };

    struct ButtonLevel {
        static constexpr Kind kKind = Kind::ButtonLevel;
        bool osd = false;
        bool user = false;
    };

    struct BlockRequest {
        static constexpr Kind kKind = Kind::BlockRequest;
        SlotIndex slot{};
        std::uint8_t pad_[3]{};
        Lba lba{};
        std::uint32_t bytes = 0;
    };
    enum class ConfStrRead : std::uint8_t { Whole, Truncated, Refused };

    struct ConfStr {
        static constexpr Kind kKind = Kind::ConfStr;
        std::uint8_t chunks = 0;
        ConfStrRead read{};
        RxSlabId chunk0{};
        RxSlabId chunk1{};
        BindGeneration bind_gen{};
        std::uint16_t bytes = 0;
        Errc err{};
    };

    struct SaveBytes {
        static constexpr Kind kKind = Kind::SaveBytes;
        SaveKind which{};
        SaveStatus status{};
        RxSlabId rel_path{};
        RxSlabId payload{};
        std::uint8_t pad_[2]{};
        CorrelationTag tag{};
    };

    struct Ps2Control {
        static constexpr Kind kKind = Kind::Ps2Control;
        Ps2ControlWord keyboard{};
        Ps2ControlWord mouse{};
    };

    struct CoreMade {
        static constexpr Kind kKind = Kind::CoreMade;
        bool made = false;
        bool restore_owed = false;
        BindGeneration bind_gen{};
        Errc err{};
    };

    struct IdentityMatched {
        static constexpr Kind kKind = Kind::IdentityMatched;
        bool dual_sdram = false;
        hal::CoreTypeByte type_byte{};
        BindGeneration bind_gen{};
        hal::Width width = hal::Width::Byte;
        hal::LwPresence lw{};
        hal::OcramPresence ocram{};
        bool board_digital = false;
    };

    struct IdentityMismatch {
        static constexpr Kind kKind = Kind::IdentityMismatch;
        BindGeneration bind_gen{};
        Errc err{};
        std::uint32_t raw_word = 0;
        bool at_accept = false;
        std::uint8_t pad_[3]{};
    };

    struct OsdMask {
        static constexpr Kind kKind = Kind::OsdMask;
        ::mister::proto::OsdMask mask{};
        bool front_end = false;
        std::uint8_t pad_{};
    };

    struct Ps2ControlEnded {
        static constexpr Kind kKind = Kind::Ps2ControlEnded;
    };

    struct StartRefused {
        static constexpr Kind kKind = Kind::StartRefused;
        BindGeneration bind_gen{};
        Errc err{};
    };

    struct RebootQuiesced {
        static constexpr Kind kKind = Kind::RebootQuiesced;
        RebootSeq seq{};
        std::uint8_t pad_[2]{};
    };

    enum class ReplyWindow : std::uint8_t {
        FbufAck,
        HdmiInt,
        GammaCap,
        FltNum,
        ShadowCap,
        AfilterProbe,
        ModeEmitted,
        kCount,
    };

    struct FrameReply {
        static constexpr Kind kKind = Kind::FrameReply;
        ReplyWindow window{};
        WindowFails fails{};
        ReplyWord word{};
        BindGeneration bind_gen{};
        std::byte pad_[2]{};
        StageGen gen{};
    };

    struct PolledWord {
        static constexpr Kind kKind = Kind::PolledWord;
        user_io::PollShape shape{};
        PollParam param{};
        hal::LinkWord word{};
        BindGeneration bind_gen{};
        std::uint8_t pad_[2]{};
    };

    struct KeyboardLeds {
        static constexpr Kind kKind = Kind::KeyboardLeds;
        hal::LinkWord word{};
    };

    struct PolledFrame {
        static constexpr Kind kKind = Kind::PolledFrame;
        static constexpr std::size_t kWords = 4;
        user_io::PollShape shape{};
        PollParam param{};
        std::array<hal::LinkWord, kWords> words{};
        BindGeneration bind_gen{};
    };

    using Alternatives = std::tuple<
        ReadyEdge,
        ButtonLevel,
        BlockRequest,
        ConfStr,
        SaveBytes,
        Ps2Control,
        CoreMade,
        IdentityMatched,
        IdentityMismatch,
        OsdMask,
        Ps2ControlEnded,
        StartRefused,
        RebootQuiesced,
        PolledWord,
        FrameReply,
        KeyboardLeds,
        PolledFrame>;
    Kind kind = Kind::ReadyEdge;
    std::uint8_t pad_[3]{};
    alignas(4) std::array<std::byte, kStore> store{};
};

static_assert(infra::MessageSum<LinkEvent> && infra::alternatives_are_total<LinkEvent>());
static_assert(sizeof(LinkEvent) == 16 && alignof(LinkEvent) == 4);
static_assert(infra::ordinal(LinkEvent::Kind::kCount) == 17);
static_assert(
    sizeof(LinkEvent::PolledFrame) == LinkEvent::kStore,
    "PolledFrame: shape@0 param@1 words@2 bind_gen@10, the store exactly"
);
static_assert(
    sizeof(LinkEvent::FrameReply) == 12 && alignof(LinkEvent::FrameReply) == 4,
    "FrameReply: window@0 fails@1 word@2 bind_gen@4 pad_@6 gen@8, no hole"
);
static_assert(
    sizeof(LinkEvent::IdentityMatched) == 8 && alignof(LinkEvent::IdentityMatched) == 2,
    "IdentityMatched: dual@0 type@1 bind_gen@2 width@4 lw@5 ocram@6 board@7, no hole"
);

inline constexpr std::size_t kLinkRxCapacity = 64;
using LinkRxRing = xthread::SpscRing<LinkEvent, kLinkRxCapacity>;

}
