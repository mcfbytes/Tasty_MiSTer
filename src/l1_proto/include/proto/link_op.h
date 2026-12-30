// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>

#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/spsc_ring.h"
#include "hal/ocram_run_edge.h"
#include "hal/reach_lend.h"
#include "proto/bit_field.h"
#include "proto/build_generation.h"
#include "proto/conf_switches.h"
#include "proto/mailbox_act.h"
#include "proto/mailbox_poll.h"
#include "proto/osd_rotation.h"
#include "proto/osd_target.h"
#include "proto/pad_directive.h"
#include "proto/paddle_pos.h"
#include "proto/ps2_frame.h"
#include "proto/ram_cart.h"
#include "proto/reset_edge.h"
#include "proto/rotation_dir.h"
#include "proto/rtc_image.h"
#include "proto/save_kind.h"
#include "proto/spinner_delta.h"
#include "proto/stick_pos.h"
#include "proto/stick_side.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"

namespace mister::proto {

struct LinkOp {
    TASTY_SEAT_EXEMPT(component);
    enum class Kind : std::uint8_t {
        HoldReset,
        ReleaseReset,
        WriteStatus,
        OsdFlush,
        JoyEmit,
        SendRtc,
        BlockAnswer,
        BindDecoders,
        BindSlot,
        FileTx,
        BindFacts,
        BindConfig,
        BindUart,
        BindSlotConfig,
        BindMount,
        RebootNow,
        ApplyCore,
        AbortSwitch,
        BindIdentity,
        BindJoy,
        JoyRelease,
        SaveUpload,
        SaveAsk,
        Ps2Frame,
        DropCore,
        AdoptCore,
        SessionUp,
        StageMount,
        StagePayload,
        StageReset,
        StageDiscPayload,
        StageCheats,
        SetOsdVisible,
        PulseOption,
        StagedFrame,
        ApplyCheats,
        SetDip,
        SetCoreOption,
        AnnounceMount,
        SetWideIndex,
        CoreReset,
        LoadFacts,
        MailboxWrite,
        AttachSave,
        DetachSave,
        MenuCtl,
        PlainDownload,
        JoyStick,
        OcramRun,
        RearmLink,
        SetKeyMap,
        EndLoading,
        ApplyUart,
        JoyPaddle,
        JoySpinner,
        SessionUpHeld,
        ResetCheats,
        SetBoardLeds,
        ReadOsdMask,
        kCount,
    };
    static constexpr std::size_t kStore = 12;

    enum class OsdShow : std::uint8_t { Off = 0, Menu = 1, Overlay = 2 };

    enum class SlotBind : std::uint8_t { Mount = 0, Unmount = 1, MountCd = 2, Announce = 3 };
    enum class DecoderTable : std::uint8_t { Census = 0, PreSession = 1 };

    enum class TeardownPicture : std::uint8_t { Leave = 0, Blank = 1 };

    [[nodiscard]] static constexpr std::uint32_t detail(SlotBind kind) noexcept {
        return static_cast<std::uint32_t>(kind);
    }

    struct HoldReset {
        static constexpr Kind kKind = Kind::HoldReset;
        TeardownPicture picture = TeardownPicture::Leave;
    };

    struct ReleaseReset {
        static constexpr Kind kKind = Kind::ReleaseReset;
    };

    struct WriteStatus {
        static constexpr Kind kKind = Kind::WriteStatus;
        BitField field{};
        std::uint8_t pad_[2]{};
        FieldValue value{};
    };

    static_assert(
        sizeof(WriteStatus) == 8
        && offsetof(WriteStatus, value) == 4
        && std::is_trivially_copyable_v<WriteStatus>
    );

    struct OsdFlush {
        static constexpr Kind kKind = Kind::OsdFlush;
        OsdRow row{};
        std::uint8_t rows = 0;
        std::byte pad_{};
        TxSlabId bytes{};
    };

    struct JoyEmit {
        static constexpr Kind kKind = Kind::JoyEmit;
        PlayerIndex player{};
        std::uint8_t pad_[3]{};
        JoyMask mask{};
        JoyMask autofire{};
    };

    struct SendRtc {
        static constexpr Kind kKind = Kind::SendRtc;
        RtcImage image{};
    };

    struct BlockAnswer {
        static constexpr Kind kKind = Kind::BlockAnswer;
        SlotIndex slot{};
        std::uint8_t pad_{};
        SectorAck ack{};
        Lba lba{};
        std::uint32_t bytes = 0;
    };

    struct BindDecoders {
        static constexpr Kind kKind = Kind::BindDecoders;
        DecoderTable table{};
        std::uint8_t pad_{};
        BindGeneration gen{};
    };

    struct BindSlot {
        static constexpr Kind kKind = Kind::BindSlot;
        SlotIndex slot{};
        SlotBind bind{};
        bool bracketed = false;
        bool sends_index = false;
        FileId path{};
        WideIoIndex index_word{};
        ActKey act_gen{};
    };

    enum class FileTxPhase : std::uint8_t {
        Whole = 0,
        Open = 1,
        Piece = 2,
        Close = 3,
        WindowOpen = 4,
        WindowClose = 5,
        Empty = 6,
        BeforeClose = 7,
    };

    struct FileTx {
        static constexpr Kind kKind = Kind::FileTx;
        FioIndexByte wire_index{};
        FileTxPhase phase = FileTxPhase::Whole;
        FileId file{};
        std::uint32_t total = 0;
        ActKey act{};
    };

    struct BindFacts {
        static constexpr Kind kKind = Kind::BindFacts;
        bool is_arcade = false;
        bool vertical = false;
        bool setname_same_dir = false;
        RotationDir rotation{};
        TxSlabId setname{};
    };

    struct BindConfig {
        static constexpr Kind kKind = Kind::BindConfig;
        bool savestate_dir_ready = false;
        bool waitmount_exhausted = false;
        OsdRotations osd_rotations{};
        TxSlabId cfg{};
        ConfSwitches conf{};
    };

    struct BindUart {
        static constexpr Kind kKind = Kind::BindUart;

        TxSlabId binding{};
    };

    struct BindSlotConfig {
        static constexpr Kind kKind = Kind::BindSlotConfig;
        FileId file{};
    };

    struct BindMount {
        static constexpr Kind kKind = Kind::BindMount;
        IoIndex index{};
        bool perform = false;
        FileId image{};
    };

    struct RebootNow {
        static constexpr Kind kKind = Kind::RebootNow;
        bool cold = false;
        bool quiesce = false;
        RebootSeq seq{};
    };

    struct ApplyCore {
        static constexpr Kind kKind = Kind::ApplyCore;
        bool loaded = false;
        std::uint8_t pad_{};
        BindGeneration gen{};
        CorrelationTag tag{};
    };

    struct AbortSwitch {
        static constexpr Kind kKind = Kind::AbortSwitch;
        Errc why{};
        BindGeneration gen{};
        CorrelationTag tag{};
    };

    struct BindIdentity {
        static constexpr Kind kKind = Kind::BindIdentity;
        TxSlabId blob{};
        bool declares_cheats = false;
        bool declares_turbo = false;
        bool declares_info = false;
        std::uint8_t pad_{};
    };

    struct BindJoy {
        static constexpr Kind kKind = Kind::BindJoy;
        bool joyswap = false;
        bool suppress_analog_followup = false;
        JoyTranslation translation = JoyTranslation::None;
        std::uint8_t pad_{};
    };

    struct JoyRelease {
        static constexpr Kind kKind = Kind::JoyRelease;
        PlayerIndex player{};
        std::uint8_t pad_[3]{};
        JoyMask mask{};
    };

    struct JoyStick {
        static constexpr Kind kKind = Kind::JoyStick;
        PlayerIndex player{};
        StickSide side = StickSide::Left;
        StickPos pos{};
    };

    struct SaveUpload {
        static constexpr Kind kKind = Kind::SaveUpload;
    };

    struct SaveAsk {
        static constexpr Kind kKind = Kind::SaveAsk;
        SaveKind which{};
        std::uint8_t pad_[3]{};
        CorrelationTag tag{};
    };

    struct Ps2Frame {
        static constexpr Kind kKind = Kind::Ps2Frame;
        ::mister::proto::Ps2Frame frame{};
    };

    struct DropCore {
        static constexpr Kind kKind = Kind::DropCore;
    };

    enum class Built : std::uint8_t { Core, NoName, NoStorage, RegistryMiss, Refused };

    struct AdoptCore {
        static constexpr Kind kKind = Kind::AdoptCore;
        static constexpr CoreBaySlot kNoSlot = kNoBaySlot;
        CoreBaySlot slot = kNoSlot;
        Built outcome = Built::Refused;
        BuildGeneration gen{};
        Errc err{};
        IdentityStamp identity{};
    };

    struct SessionUp {
        static constexpr Kind kKind = Kind::SessionUp;
        RtcImage rtc{};
    };

    struct StageMount {
        static constexpr Kind kKind = Kind::StageMount;
        SlotIndex slot{};
        bool same_game = false;
        FileId path{};
        ActKey act_gen{};
    };

    enum class StagePhase : std::uint8_t { Whole = 0, Open = 1, Piece = 2, Close = 3 };

    struct StagePayload {
        static constexpr Kind kKind = Kind::StagePayload;
        FileId payload{};
        WideIoIndex dest{};
        RegionCode region = RegionCode::kNone;
        bool progress = false;
        StagePhase phase = StagePhase::Whole;

        std::uint8_t copy_word = 0;
        std::uint16_t chunk = 0;
        ActKey16 act{};
    };

    struct StageReset {
        static constexpr Kind kKind = Kind::StageReset;
    };

    struct StageDiscPayload {
        static constexpr Kind kKind = Kind::StageDiscPayload;
        bool reset = false;
        bool facts_only = false;
        std::uint16_t libcrypt_mask = 0;
        RamCart ram_cart = RamCart::None;
        std::array<std::uint8_t, 3> pad_{};
    };

    struct StageCheats {
        static constexpr Kind kKind = Kind::StageCheats;
        FileId path{};
        bool same_game = false;
        std::uint8_t pad_{};
    };

    struct SetOsdVisible {
        static constexpr Kind kKind = Kind::SetOsdVisible;
        OsdShow show{};
        OsdTarget target = OsdTarget::All;
    };

    struct PulseOption {
        static constexpr Kind kKind = Kind::PulseOption;
        StatusBit bit{};
    };

    struct StagedFrame {
        static constexpr Kind kKind = Kind::StagedFrame;
        StageSlot slot{};
        std::byte pad_{};
        BindGeneration bind_gen{};
        StageGen gen{};
    };

    static_assert(
        sizeof(StagedFrame) == 8 && alignof(StagedFrame) == 4,
        "StagedFrame: slot@0 pad_@1 bind_gen@2 gen@4, no hole"
    );

    struct ApplyCheats {
        static constexpr Kind kKind = Kind::ApplyCheats;
    };

    struct SetDip {
        static constexpr Kind kKind = Kind::SetDip;
        DipRowIndex row{};
        DipChoice choice{};
    };

    struct SetCoreOption {
        static constexpr Kind kKind = Kind::SetCoreOption;
        OptionRowIndex row{};
        std::uint8_t pad_[3]{};
        FieldValue choice{};
    };

    struct AnnounceMount {
        static constexpr Kind kKind = Kind::AnnounceMount;
        SlotIndex slot{};
        bool loaded = false;
    };

    struct SetWideIndex {
        static constexpr Kind kKind = Kind::SetWideIndex;
        WideIoIndex dest{};
    };

    struct CoreReset {
        static constexpr Kind kKind = Kind::CoreReset;
        ResetEdge edge{};
    };

    struct LoadFacts {
        static constexpr Kind kKind = Kind::LoadFacts;

        enum class Mount : std::uint8_t { AtClose, Now };
        TxSlabId facts{};
        FileId image{};
        FileId save{};
        Mount mount = Mount::AtClose;
        std::uint8_t pad_{};
    };

    struct AttachSave {
        static constexpr Kind kKind = Kind::AttachSave;
        SlotIndex slot{};
        bool manual = false;
        FileId path{};
        ActKey act{};
    };

    struct DetachSave {
        static constexpr Kind kKind = Kind::DetachSave;
        SlotIndex slot{};
        std::uint8_t pad_[3]{};
        ActKey act{};
    };

    struct MailboxWrite {
        static constexpr Kind kKind = Kind::MailboxWrite;

        static constexpr UioOp kNoCommand = UioOp::Status;
        UioOp opcode = kNoCommand;
        MailboxPoll poll = MailboxPoll::Keep;
        std::byte pad_{};
        CompanionBindGen gen{};
        MailboxWords words{};
    };

    struct MenuCtl {
        static constexpr Kind kKind = Kind::MenuCtl;
        bool enable = false;
    };

    struct PlainDownload {
        static constexpr Kind kKind = Kind::PlainDownload;
        FileId payload{};
        WideIoIndex dest{};
        StagePhase phase = StagePhase::Whole;
        hal::Width framing{};
    };

    struct OcramRun {
        static constexpr Kind kKind = Kind::OcramRun;
        hal::OcramRunEdge edge = hal::OcramRunEdge::Drop;
        std::byte pad_[3]{};
    };

    struct RearmLink {
        static constexpr Kind kKind = Kind::RearmLink;
        hal::ReachLend reach{};
        BindGeneration gen{};
        std::byte pad_[2]{};
    };

    struct SetKeyMap {
        static constexpr Kind kKind = Kind::SetKeyMap;
        ConfSwitches conf{};
    };

    struct EndLoading {
        static constexpr Kind kKind = Kind::EndLoading;
        BindGeneration gen{};
    };

    struct ApplyUart {
        static constexpr Kind kKind = Kind::ApplyUart;
        bool teardown = false;
    };

    struct JoyPaddle {
        static constexpr Kind kKind = Kind::JoyPaddle;
        PlayerIndex player{};
        PaddlePos pos{};
    };

    struct JoySpinner {
        static constexpr Kind kKind = Kind::JoySpinner;
        PlayerIndex player{};
        SpinnerDelta step{};
    };

    struct SessionUpHeld {
        static constexpr Kind kKind = Kind::SessionUpHeld;
        RtcImage rtc{};
    };

    struct ResetCheats {
        static constexpr Kind kKind = Kind::ResetCheats;
    };

    struct SetBoardLeds {
        static constexpr Kind kKind = Kind::SetBoardLeds;
        hal::LinkWord word{};
    };

    struct ReadOsdMask {
        static constexpr Kind kKind = Kind::ReadOsdMask;
    };

    using Alternatives = std::tuple<
        HoldReset,
        ReleaseReset,
        WriteStatus,
        OsdFlush,
        JoyEmit,
        SendRtc,
        BlockAnswer,
        BindDecoders,
        BindSlot,
        FileTx,
        BindFacts,
        BindConfig,
        BindUart,
        BindSlotConfig,
        BindMount,
        RebootNow,
        ApplyCore,
        AbortSwitch,
        BindIdentity,
        BindJoy,
        JoyRelease,
        SaveUpload,
        SaveAsk,
        Ps2Frame,
        DropCore,
        AdoptCore,
        SessionUp,
        StageMount,
        StagePayload,
        StageReset,
        StageDiscPayload,
        StageCheats,
        SetOsdVisible,
        PulseOption,
        StagedFrame,
        ApplyCheats,
        SetDip,
        SetCoreOption,
        AnnounceMount,
        SetWideIndex,
        CoreReset,
        LoadFacts,
        MailboxWrite,
        AttachSave,
        DetachSave,
        MenuCtl,
        PlainDownload,
        JoyStick,
        OcramRun,
        RearmLink,
        SetKeyMap,
        EndLoading,
        ApplyUart,
        JoyPaddle,
        JoySpinner,
        SessionUpHeld,
        ResetCheats,
        SetBoardLeds,
        ReadOsdMask>;
    Kind kind = Kind::HoldReset;
    std::uint8_t pad_[3]{};
    alignas(std::uint32_t) std::array<std::byte, kStore> store{};
};

static_assert(infra::MessageSum<LinkOp> && infra::alternatives_are_total<LinkOp>());
static_assert(sizeof(LinkOp) == 16 && alignof(LinkOp) == alignof(std::uint32_t));
static_assert(infra::ordinal(LinkOp::Kind::kCount) == 59);

[[nodiscard]] constexpr bool sets_region(const LinkOp::StagePayload& a) noexcept {
    return a.region != RegionCode::kNone;
}

inline constexpr std::size_t kLinkTxCapacity = 64;
using LinkTxRing = xthread::SpscRing<LinkOp, kLinkTxCapacity>;

}
