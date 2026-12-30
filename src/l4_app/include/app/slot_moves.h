// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "app/link_op_facts.h"
#include "infra/message_sum.h"
#include "proto/block_geometry.h"
#include "proto/link_op.h"
#include "proto/types.h"

namespace mister::app {

struct NamedSlotRoutes {
    template <class A>
    static constexpr bool routed = std::is_same_v<A, proto::LinkOp::BindSlot>
        || std::is_same_v<A, proto::LinkOp::BindMount>
        || std::is_same_v<A, proto::LinkOp::AttachSave>
        || std::is_same_v<A, proto::LinkOp::DetachSave>
        || std::is_same_v<A, proto::LinkOp::AnnounceMount>;
};

struct NamedSlot {
    using Result = proto::BlockSlotMask;

    Result on(const proto::LinkOp::BindSlot& a) const noexcept { return only_(a.slot); }

    Result on(const proto::LinkOp::BindMount& a) const noexcept {
        return a.perform ? only_(a.index.block_slot()) : Result{};
    }

    Result on(const proto::LinkOp::AttachSave& a) const noexcept { return only_(a.slot); }

    Result on(const proto::LinkOp::DetachSave& a) const noexcept { return only_(a.slot); }

    Result on(const proto::LinkOp::AnnounceMount& a) const noexcept {
        return only_(a.slot).with(proto::SlotIndex{0});
    }

    Result misrouted(const proto::LinkOp&) const noexcept { return {}; }

private:
    [[nodiscard]] static constexpr Result only_(proto::SlotIndex slot) noexcept {
        return slot.in_block_slots() ? Result{}.with(slot) : Result{};
    }
};

struct LoadSlotRoutes {
    template <class A>
    static constexpr bool routed = std::is_same_v<A, proto::LinkOp::LoadFacts>
        || std::is_same_v<A, proto::LinkOp::FileTx>
        || std::is_same_v<A, proto::LinkOp::PlainDownload>
        || std::is_same_v<A, proto::LinkOp::StagePayload>;
};

class LoadSlots {
public:
    using Result = proto::BlockSlotMask;

    explicit constexpr LoadSlots(bool save_channel) noexcept
        : plan_(save_channel ? Result::every() : Result{}) {}

    Result on(const proto::LinkOp::LoadFacts& a) const noexcept {
        return a.mount == proto::LinkOp::LoadFacts::Mount::Now ? plan_ : Result{};
    }

    Result on(const proto::LinkOp::FileTx& a) const noexcept {
        using Phase = proto::LinkOp::FileTxPhase;
        switch (a.phase) {
            case Phase::Open:
            case Phase::WindowOpen:
            case Phase::Piece:
                return plan_;

            case Phase::Whole:
            case Phase::Close:
            case Phase::WindowClose:
            case Phase::Empty:
            case Phase::BeforeClose:
                return plan_.with(proto::SlotIndex{0});
        }
        return plan_.with(proto::SlotIndex{0});
    }

    Result on(const proto::LinkOp::PlainDownload& a) const noexcept { return opening_(a.phase); }

    Result on(const proto::LinkOp::StagePayload& a) const noexcept { return opening_(a.phase); }

    Result misrouted(const proto::LinkOp&) const noexcept { return {}; }

private:
    [[nodiscard]] Result opening_(proto::LinkOp::StagePhase phase) const noexcept {
        using Phase = proto::LinkOp::StagePhase;
        return phase == Phase::Whole || phase == Phase::Open ? plan_ : Result{};
    }

    Result plan_;
};

[[nodiscard]] inline proto::BlockSlotMask moved_slots(
    const proto::LinkOp& op,
    bool save_channel
) noexcept {
    switch (slot_moves_for(infra::kind_of(op))) {
        case SlotMoves::Named: {
            NamedSlot named;
            return infra::dispatch<NamedSlotRoutes>(op, named);
        }
        case SlotMoves::Load: {
            LoadSlots load{save_channel};
            return infra::dispatch<LoadSlotRoutes>(op, load);
        }
        case SlotMoves::Every:
            return proto::BlockSlotMask::every();
        case SlotMoves::None:
        case SlotMoves::Presented:
            break;
    }
    return {};
}

}
