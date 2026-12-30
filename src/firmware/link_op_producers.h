// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>

#include "app/link_op_facts.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link_op.h"

namespace mister::app {
class BindTail;
class BoardReboot;
class CmdRouter;
class CmosKeeper;
class CompanionWalk;
class ConfigSaves;
class ContentPick;
class CoreBuilder;
class CoreSwitch;
class FileTxPieces;
class KeyMapLatch;
class LadderHostAdapter;
template <SeatTag Producer>
class LinkTxChannel;
class LinkSession;
class LoadLadder;
class LoadWalk;
class MachineServant;
class ManifestLadder;
class MglPlayer;
class MountQueue;
class RtcCadence;
class SaveOwnerMounts;
class SessionOwner;
class VideoStager;

namespace replay {
class SettleStage;
}

namespace input {
class InputDecode;
class LinkPadSink;
class Ps2Egress;
}
}

namespace mister::cores {
class BootLadder;
class PayloadPieces;

namespace cd {
class SaturnLadder;
}

namespace st {
class StMediaLadder;
}
}

namespace mister::ui {
class CheatsPage;
class CoreSettingsPage;
class DipsPage;
class FrontEndBackground;
class FrontEndConsoleFlag;
struct HdCheatsState;
struct HdDipsState;
struct HdStateSlotsState;
struct HdTableState;
class OptionsDesk;
class UiRound;
}

namespace mister::fw {
class TastySession;
}

namespace mister::app {

template <proto::LinkOp::Kind K, class... P>
struct OpProducer {
    static constexpr proto::LinkOp::Kind kKind = K;
    static constexpr std::size_t kProducers = sizeof...(P);
};

template <proto::LinkOp::Kind K, const std::string_view& Why>
struct OpUnproduced {
    static constexpr proto::LinkOp::Kind kKind = K;
    static constexpr std::string_view kWhy = Why;
};

using LinkOpProducers = std::tuple<
    OpProducer<proto::LinkOp::Kind::HoldReset, CoreSwitch, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::ReleaseReset, SessionOwner>,
    OpProducer<
        proto::LinkOp::Kind::WriteStatus,
        BindTail,
        ConfigSaves,
        FileTxPieces,
        LoadWalk,
        replay::SettleStage,
        cores::BootLadder,
        ui::FrontEndBackground,
        ui::FrontEndConsoleFlag,
        ui::HdStateSlotsState,
        ui::OptionsDesk>,
    OpUnproduced<proto::LinkOp::Kind::OsdFlush, kOwedOsdFlush>,
    OpProducer<proto::LinkOp::Kind::JoyEmit, input::LinkPadSink>,
    OpProducer<proto::LinkOp::Kind::SendRtc, RtcCadence>,
    OpUnproduced<proto::LinkOp::Kind::BlockAnswer, kOwedBlockAnswer>,
    OpProducer<proto::LinkOp::Kind::BindDecoders, CoreSwitch, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::BindSlot, LoadLadder, LoadWalk, MountQueue, cores::BootLadder>,
    OpProducer<proto::LinkOp::Kind::FileTx, ContentPick, FileTxPieces, LoadLadder>,
    OpProducer<proto::LinkOp::Kind::BindFacts, BindTail>,
    OpProducer<proto::LinkOp::Kind::BindConfig, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::BindUart, BindTail>,
    OpProducer<proto::LinkOp::Kind::BindSlotConfig, ConfigSaves>,
    OpProducer<
        proto::LinkOp::Kind::BindMount,
        MountQueue,
        cores::BootLadder,
        cores::st::StMediaLadder>,
    OpProducer<proto::LinkOp::Kind::RebootNow, BoardReboot>,
    OpProducer<proto::LinkOp::Kind::ApplyCore, CoreSwitch, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::AbortSwitch, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::BindIdentity, BindTail>,
    OpProducer<proto::LinkOp::Kind::BindJoy, BindTail>,
    OpProducer<proto::LinkOp::Kind::JoyRelease, input::LinkPadSink>,
    OpProducer<proto::LinkOp::Kind::SaveUpload, CmosKeeper, ConfigSaves>,
    OpProducer<proto::LinkOp::Kind::SaveAsk, ConfigSaves>,
    OpProducer<proto::LinkOp::Kind::Ps2Frame, input::Ps2Egress>,
    OpProducer<proto::LinkOp::Kind::DropCore, CoreSwitch>,
    OpProducer<proto::LinkOp::Kind::AdoptCore, CoreBuilder>,
    OpProducer<proto::LinkOp::Kind::SessionUp, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::StageMount, cores::BootLadder>,
    OpProducer<
        proto::LinkOp::Kind::StagePayload,
        LoadLadder,
        LoadWalk,
        ManifestLadder,
        cores::PayloadPieces>,
    OpProducer<proto::LinkOp::Kind::StageReset, cores::BootLadder>,
    OpProducer<proto::LinkOp::Kind::StageDiscPayload, cores::BootLadder, cores::cd::SaturnLadder>,
    OpProducer<proto::LinkOp::Kind::StageCheats, cores::BootLadder>,
    OpProducer<proto::LinkOp::Kind::SetOsdVisible, fw::TastySession, ui::UiRound>,
    OpProducer<
        proto::LinkOp::Kind::PulseOption,
        ConfigSaves,
        LinkSession,
        MglPlayer,
        ui::DipsPage,
        ui::HdDipsState>,
    OpProducer<proto::LinkOp::Kind::StagedFrame, VideoStager>,
    OpProducer<proto::LinkOp::Kind::ApplyCheats, ui::CheatsPage, ui::HdCheatsState>,
    OpProducer<proto::LinkOp::Kind::SetDip, ConfigSaves, ui::DipsPage, ui::HdDipsState>,
    OpProducer<proto::LinkOp::Kind::SetCoreOption, ui::CoreSettingsPage, ui::HdTableState>,
    OpProducer<proto::LinkOp::Kind::AnnounceMount, cores::BootLadder>,
    OpProducer<proto::LinkOp::Kind::SetWideIndex, cores::BootLadder>,
    OpProducer<proto::LinkOp::Kind::CoreReset, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::LoadFacts, LinkTxChannel<SeatTag::Main>>,
    OpProducer<
        proto::LinkOp::Kind::MailboxWrite,
        CompanionWalk,
        MachineServant,
        SaveOwnerMounts,
        cores::BootLadder>,
    OpProducer<proto::LinkOp::Kind::AttachSave, LoadWalk, MountQueue, cores::BootLadder>,
    OpProducer<proto::LinkOp::Kind::DetachSave, MountQueue>,
    OpProducer<proto::LinkOp::Kind::MenuCtl, ui::UiRound>,
    OpProducer<proto::LinkOp::Kind::PlainDownload, cores::PayloadPieces>,
    OpProducer<proto::LinkOp::Kind::JoyStick, input::LinkPadSink>,
    OpProducer<proto::LinkOp::Kind::OcramRun, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::RearmLink, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::SetKeyMap, KeyMapLatch>,
    OpProducer<proto::LinkOp::Kind::EndLoading, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::ApplyUart, BindTail>,
    OpProducer<proto::LinkOp::Kind::JoyPaddle, input::LinkPadSink>,
    OpProducer<proto::LinkOp::Kind::JoySpinner, input::LinkPadSink>,
    OpProducer<proto::LinkOp::Kind::SessionUpHeld, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::ResetCheats, SessionOwner>,
    OpProducer<proto::LinkOp::Kind::SetBoardLeds, input::InputDecode>,
    OpProducer<proto::LinkOp::Kind::ReadOsdMask, SessionOwner>>;

namespace detail {
template <class T>
struct IsOpUnproduced : std::false_type {};

template <proto::LinkOp::Kind K, const std::string_view& W>
struct IsOpUnproduced<OpUnproduced<K, W>> : std::true_type {};

template <class T>
struct OpEntry;

template <proto::LinkOp::Kind K, class... P>
struct OpEntry<OpProducer<K, P...>> {
    static constexpr proto::LinkOp::Kind kKind = K;
    static constexpr bool kWellFormed = sizeof...(P) > 0;
};

template <proto::LinkOp::Kind K, const std::string_view& W>
struct OpEntry<OpUnproduced<K, W>> {
    static constexpr proto::LinkOp::Kind kKind = K;
    static constexpr bool kWellFormed = true;
};
}

template <class List>
consteval bool producers_cover_each_op_kind() {
    std::array<unsigned, infra::ordinal(proto::LinkOp::Kind::kCount)> seen{};
    bool well_formed = true;
    [&]<class... E>(std::tuple<E...>*) {
        (
            [&] {
                constexpr auto e = detail::OpEntry<E>{};
                ++seen[infra::ordinal(e.kKind)];
                well_formed = well_formed && e.kWellFormed;
            }(),
            ...);
    }(static_cast<List*>(nullptr));
    for (unsigned n : seen)
        if (n != 1)
            return false;
    return well_formed;
}

static_assert(
    producers_cover_each_op_kind<LinkOpProducers>(),
    "every LinkOp kind is in exactly one OpProducer (with a producer) or one "
    "OpUnproduced entry"
);

}
