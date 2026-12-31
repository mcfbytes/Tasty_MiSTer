// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "svc/types.h"
#include "app/file_intern.h"
#include "app/file_tx_level.h"
#include "app/link_tx_channel.h"
#include "app/ocram_lane_writer.h"
#include "app/owner_io.h"
#include "app/load_key.h"
#include "app/path_text.h"
#include "app/rung.h"
#include "app/save_ref.h"
#include "cores/file_tx.h"
#include "cores/game_mark.h"
#include "cores/held_saves.h"
#include "cores/load_plan.h"
#include "cores/loader.h"
#include "cores/payload_pieces.h"
#include "cores/progress.h"
#include "cores/wire_chunk.h"
#include "hal/types.h"
#include "infra/prelude.h"
#include "os/deadline.h"
#include "infra/error.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/link/spi_fio_queue.h"
#include "proto/types.h"
#include "svc/file.h"

namespace mister::app {

struct FileTxStamp {
    SaveRef save{};
    ContentEdge edge = ContentEdge::Content;
    bool companion = false;

    std::optional<svc::Crc32> key{};
    cores::GameMark mark{};

    [[nodiscard]] bool any() const noexcept { return save.any() || edge != ContentEdge::Content; }
};

class FileTxPieces final : public Rung {
    TASTY_SEAT_RESIDENT(Main);

public:
    [[nodiscard]] static constexpr proto::FileSize piece_bytes(hal::Width w) noexcept {
        return proto::FileSize{
            cores::PayloadPieces::piece_bytes(cores::WireChunk::of(cores::kFileTxChunkBytes), w)
        };
    }

    struct LastOp {
        proto::ActKey act{};
        proto::FileOffset from{};
        svc::Crc32 crc{};
        bool shaped = false;
        bool saved = false;
        ContentEdge edge = ContentEdge::Content;
        bool remounts_saves = false;
    };

    [[nodiscard]] static Ex<FileTxPieces> start(
        std::unique_ptr<svc::IFile> file,
        proto::FileSize total,
        proto::WideIoIndex wire_index,
        std::string_view path,
        FileTxStamp stamp = {},
        std::unique_ptr<cores::ILoader> loader = nullptr,
        const cores::TransferRow& row = {}
    );

    [[nodiscard]] static Ex<FileTxPieces> resume(
        std::unique_ptr<svc::IFile> file,
        proto::FileSize total,
        proto::WideIoIndex wire_index,
        std::string_view path,
        proto::FileOffset from,
        svc::Crc32 crc,
        ContentEdge edge
    );

    void arm_swap(cores::SaveSwap swap) { swap_.emplace(std::move(swap)); }

    [[nodiscard]] std::optional<cores::HeldSaves> swapped_saves() const noexcept {
        return swapped_;
    }

    [[nodiscard]] Pass step(
        LinkTxChannel<SeatTag::Main>& inbox,
        const FileTxLevelCell& level,
        proto::ActKey act,
        hal::Width width
    );

    [[nodiscard]] bool ready(
        const LinkTxChannel<SeatTag::Main>& inbox,
        const FileTxLevelCell& level
    ) const noexcept;

    [[nodiscard]] bool wants_pass(
        const LinkTxChannel<SeatTag::Main>& inbox,
        const FileTxLevelCell& level
    ) const noexcept override;
    [[nodiscard]] Rung::Pass step(const RungEdges& edges, IRungHost& owner) override;

    [[nodiscard]] proto::FileOffset sent() const noexcept { return sent_; }

    [[nodiscard]] proto::FileSize total() const noexcept { return total_; }

    [[nodiscard]] proto::WideIoIndex wire_index() const noexcept { return wire_index_; }

    [[nodiscard]] std::string_view path() const noexcept { return path_.view(); }

    [[nodiscard]] LastOp last_op() const noexcept { return last_; }

    [[nodiscard]] bool companion_follows() const noexcept { return stamp_.companion; }

    [[nodiscard]] cores::GameMark game_mark() const noexcept {
        TASTY_SEAT_BODY(FileTxPieces);
        return loader_ ? loader_->game_mark() : stamp_.mark;
    }

    [[nodiscard]] cores::LoadNotice notice() const noexcept {
        TASTY_SEAT_BODY(FileTxPieces);
        return loader_ ? loader_->notice() : cores::LoadNotice{};
    }

    [[nodiscard]] std::unique_ptr<svc::IFile> take_file() noexcept { return std::move(file_); }

    void abandon(OwnerIo& io) noexcept;

    [[nodiscard]] infra::Tally rewinds() const noexcept { return rewinds_; }

    [[nodiscard]] bool resumed() const noexcept { return crc_.has_value(); }

private:
    FileTxPieces(
        std::unique_ptr<svc::IFile> file,
        proto::FileSize total,
        proto::WideIoIndex wire_index,
        FileTxStamp stamp,
        std::unique_ptr<cores::ILoader> loader,
        cores::TransferRow row
    )
        : file_(std::move(file)),
          loader_(std::move(loader)),
          row_(std::move(row)),
          total_(total),
          key_(total.file_word<std::uint64_t>()),
          wire_index_(wire_index),
          stamp_(stamp) {}

    struct Outstanding {
        proto::ActKey act{};
        proto::FileOffset from{};
        proto::FileSize bytes{};
    };

    [[nodiscard]] std::optional<FileTxLevel> answer_(const FileTxLevelCell& level) const noexcept;

    [[nodiscard]] svc::Crc32 file_key_() const noexcept {
        TASTY_SEAT_BODY(FileTxPieces);
        return crc_.value_or(stamp_.key.value_or(key_.value()));
    }

    [[nodiscard]] bool stage_(proto::FileSize piece);

    [[nodiscard]] Pass fail_(LinkTxChannel<SeatTag::Main>& inbox);
    [[nodiscard]] Pass cut_(LinkTxChannel<SeatTag::Main>& inbox);

    [[nodiscard]] Pass step_off_link_(const RungEdges& edges, IRungHost& owner);
    [[nodiscard]] Pass off_link_data_(const RungEdges& edges, IRungHost& owner);
    [[nodiscard]] Pass off_link_close_acts_(const RungEdges& edges, IRungHost& owner);
    [[nodiscard]] Pass off_link_cut_(IRungHost& owner);

    [[nodiscard]] Pass off_link_refused_(const Error& why, IRungHost& owner);

    [[nodiscard]] Pass park_(OcramLaneWriter& lane, OcramLaneWriter::Wait on) noexcept;

    [[nodiscard]] Rung::Pass step_swap_(const RungEdges& edges, IRungHost& owner);

    [[nodiscard]] Rung::Pass stream_(const RungEdges& edges, IRungHost& owner);

    [[nodiscard]] Rung::Pass release_(LinkTxChannel<SeatTag::Main>& inbox, Rung::Pass end);

    [[nodiscard]] std::optional<bool> off_link_answer_(const FileTxLevelCell& level) const noexcept;

    void off_link_progress_(OwnerIo& io) noexcept;

    void off_link_dismiss_(OwnerIo& io) noexcept;

    std::unique_ptr<svc::IFile> file_;
    std::unique_ptr<cores::ILoader> loader_;
    cores::TransferRow row_;
    std::optional<FileIntern> staged_{};
    proto::FileSize total_;
    proto::FileOffset sent_{};
    proto::FileOffset keyed_to_{};
    LoadKey key_;
    std::optional<svc::Crc32> crc_{};
    proto::WideIoIndex wire_index_;
    FileTxStamp stamp_;
    std::optional<hal::Width> width_{};
    bool cut_owed_ = false;
    bool facts_sent_ = false;
    infra::Tally pieces_{};
    infra::Tally rewinds_{};
    std::optional<Outstanding> outstanding_{};
    LastOp last_{};
    std::optional<std::uint32_t> slab_full_at_{};
    PathText path_{};

    enum class OffLink : std::uint8_t {
        Open,
        Opening,
        Data,
        Acts,
        Before,
        Answering,
        End,
        Close,
        Cut
    };
    std::optional<bool> off_link_{};
    OffLink off_step_ = OffLink::Open;
    proto::ActKey off_act_{};
    proto::FileOffset staged_at_{};
    bool lane_waiting_ = false;
    bool cut_ended_ = false;
    bool framed_ = false;
    cores::Progress bar_{};

    enum class SwapStep : std::uint8_t { Facts, PulseOn, PulseOff, Hold };
    std::optional<cores::SaveSwap> swap_{};
    std::optional<cores::HeldSaves> swapped_{};
    SwapStep swap_step_ = SwapStep::Facts;
    os::Deadline pulse_due_ = os::Deadline::immediate();
    bool held_ = false;
    std::optional<Rung::Pass> owed_end_{};
};

}
