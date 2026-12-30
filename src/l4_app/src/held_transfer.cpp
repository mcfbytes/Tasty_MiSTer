// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/held_transfer.h"

#include "app/core_loading.h"
#include "app/delivered.h"
#include "app/link_tx_channel.h"
#include "proto/link/wire.h"

namespace mister::app {

namespace {

using LineWindow = proto::link::LinkLine::Window;
using Word = proto::link::LinkLine::Word;

}

HeldTransfer::HeldTransfer(const Wiring& w) noexcept
    : machine_(w.machine),
      advise_site_(w.advise_site),
      cheats_(w.cheats),
      osd_(w.osd),
      window_jobs_(w.window_jobs),
      ftx_level_cell_(w.file_tx_level_cell) {}

Delivered HeldTransfer::on(
    const proto::LinkOp::FileTx& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    using Phase = proto::LinkOp::FileTxPhase;

    const bool spends = a.phase != Phase::Whole && a.phase != Phase::Empty;

    const bool window = a.phase == Phase::WindowOpen || a.phase == Phase::WindowClose;

    const bool role = a.phase == Phase::BeforeClose
        ? off_link_.has_value()
        : ctx.core.has_value() && (window ? ctx.core->window_load() : ctx.core->stream_load());
    if (!ctx.core.has_value()
        || machine_.state() == SessionState::Failed
        || (!role && a.phase != Phase::Whole)) {
        if (a.phase != Phase::Whole)
            ++tally_.file_tx_piece_drops;

        if (a.phase == Phase::WindowOpen)
            publish_window_level(a.act, false, tx);
        if (!window)
            publish_stream(a.act, false);
        return Delivered{ILinkEncoder::Outcome::Dropped, spends};
    }

    const bool closes = a.phase == Phase::Close
        || a.phase == Phase::WindowClose
        || a.phase == Phase::BeforeClose;
    const bool opens_off_link = (a.phase == Phase::Open || a.phase == Phase::WindowOpen)
        && !link_carries(downloads_);
    if (opens_off_link || (closes && off_link_.has_value()))
        return off_link_file_tx_(a, ctx, tx);
    const infra::OptRef<const InternedFile> file = ctx.tx.file(a.file);

    if (a.phase == Phase::Whole && file && !admit_whole_(*file, ctx, tx.wire.port().width())) {
        publish_stream(a.act, false);
        return Delivered{ILinkEncoder::Outcome::Dropped, spends};
    }
    cut_stage_(tx);
    if (a.phase == Phase::Whole || a.phase == Phase::Close || a.phase == Phase::Empty)
        arm_open_save_(file, ctx.tx);

    const std::optional<Delivered::Edge> answered = (window || ctx.core->stream_load())
        ? stream_file_tx_(a, file, *ctx.core, tx)
        : std::nullopt;
    const bool ok = answered.has_value();
    const Delivered::Edge edge = answered.value_or(Delivered::Edge::None);
    open_save_.reset();
    if (!window && !(ok && tx.wire.line().core_holds()))
        publish_stream(a.act, ok);
    if (!ok)
        return Delivered{ILinkEncoder::Outcome::Dropped, spends};
    return Delivered{ILinkEncoder::Outcome::Encoded, spends, edge};
}

Delivered HeldTransfer::on(
    const proto::LinkOp::StagePayload& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    using Phase = proto::LinkOp::StagePhase;

    const bool off_link = !link_carries(downloads_)
        && a.copy_word == 0
        && (a.phase == Phase::Open || a.phase == Phase::Close);
    const ILinkEncoder::Outcome r = off_link ? off_link_stage_payload_(a, ctx, tx)
                                             : stage_payload_(a, ctx, tx);
    echo_payload_act_(a, r != ILinkEncoder::Outcome::Dropped);

    return Delivered{r, !off_link && a.payload != proto::FileId{} && a.copy_word == 0};
}

Delivered HeldTransfer::on(
    const proto::LinkOp::PlainDownload& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    using Phase = proto::LinkOp::StagePhase;

    if (tx.wire.line().window() == LineWindow::PlainDat && !keeps_window(a))
        release_window(tx.wire);
    const bool opens = a.phase == Phase::Whole || a.phase == Phase::Open;
    const bool closes = a.phase == Phase::Whole || a.phase == Phase::Close;
    const bool spends = a.payload != proto::FileId{};
    infra::OptRef<const InternedFile> file{};
    std::span<const std::uint8_t> bytes{};
    if (a.payload != proto::FileId{}) {
        file = ctx.tx.file(a.payload);
        if (!file)
            return Delivered{drop_plain_(tx), spends};
        bytes = file->bytes;
    }
    if (opens) {
        cut_stage_(tx);
        cut_load_(ctx.core, tx);

        if (!tx.wire.take_window(LineWindow::Plain)) {
            return Delivered{drop_plain_(tx), spends};
        }
        auto ds = proto::link::DownloadSession::begin(tx.wire.port(), a.dest);
        tx.wire.line().note(tx.wire.port(), Word::Download);
        if (!ds) {
            tx.wire.line().release(LineWindow::Plain);
            return Delivered{ILinkEncoder::Outcome::Dropped, spends};
        }
        plain_ds_.emplace(std::move(*ds));
        if (auto r = plain_ds_->open_dat(tx.wire.port(), a.framing); !r)
            return Delivered{drop_plain_(tx), spends};
        tx.wire.line().grip();
    } else if (!plain_ds_) {
        return Delivered{drop_plain_(tx), spends};
    }

    if (a.phase == Phase::Close && !file) {
        end_plain_(tx);
        ++tally_.stage_cuts;
        return Delivered{ILinkEncoder::Outcome::Encoded, false};
    }
    if (!file)
        return Delivered{drop_plain_(tx), spends};

    if (hal::words(a.framing, bytes.size()) > proto::link::tightest_load_budget_words()) {
        return Delivered{drop_plain_(tx), spends};
    }

    if (!plain_ds_->dat_held()) {
        if (auto r = plain_ds_->open_dat(tx.wire.port(), a.framing); !r)
            return Delivered{drop_plain_(tx), spends};
        tx.wire.line().grip();
    }
    if (auto r = plain_ds_->feed(tx.wire.port(), bytes); !r)
        return Delivered{drop_plain_(tx), spends};
    if (closes)
        end_plain_(tx);
    return Delivered{ILinkEncoder::Outcome::Encoded, spends};
}

bool HeldTransfer::keeps_window(const proto::LinkOp::PlainDownload& a) const noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    if (!plain_ds_)
        return false;
    using Phase = proto::LinkOp::StagePhase;
    if (a.phase != Phase::Piece && a.phase != Phase::Close)
        return false;
    return a.dest == plain_ds_->index();
}

void HeldTransfer::release_window(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    if (plain_ds_)
        plain_ds_->release_dat(wire.port());
    wire.line().loosen();
}

void HeldTransfer::echo_payload_act_(const proto::LinkOp::StagePayload& a, bool encoded) noexcept {
    if (a.act && !copy_ds_ && !length_act_)
        publish_payload_echo(a.act.widen(), encoded);
}

ILinkEncoder::Outcome HeldTransfer::stage_payload_(
    const proto::LinkOp::StagePayload& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) noexcept {
    using Phase = proto::LinkOp::StagePhase;
    const bool opens = a.phase == Phase::Whole || a.phase == Phase::Open;
    const bool closes = a.phase == Phase::Whole || a.phase == Phase::Close;
    const bool has_staging = ctx.core.has_value() && ctx.core->staging_core();

    if (!ctx.core.has_value() || (!has_staging && proto::sets_region(a))) {
        return drop_stage_(tx);
    }
    infra::OptRef<const InternedFile> file{};
    std::span<const std::uint8_t> bytes{};
    if (a.payload != proto::FileId{}) {
        file = ctx.tx.file(a.payload);
        if (!file)
            return drop_stage_(tx);
        bytes = file->bytes;
    }

    const bool load_phase = a.phase == Phase::Whole && CoreLoading::starting(ctx.loading);
    if (!load_phase && !stage_fits_round_(tx.wire.port().width(), bytes.size()))
        return drop_stage_(tx);
    if (a.copy_word != 0) {
        return a.phase == Phase::Whole ? stage_copy_(a, bytes, tx) : drop_stage_(tx);
    }
    if (a.phase == Phase::Whole && file && bytes.empty() && file->aux != 0) {
        return stage_length_(a, *file, tx);
    }

    if (a.phase == Phase::Close && !file) {
        if (!stage_open_)
            return drop_stage_(tx);
        cut_stage_(tx);
        return ILinkEncoder::Outcome::Encoded;
    }
    if (opens) {
        cut_stage_(tx);
        cut_load_(ctx.core, tx);
        proto::SessionParams params{};
        if (file) {
            params.ext = file->ext.view();
            params.aux = proto::AuxValue{file->aux};
        }
        auto ds = proto::ImageBracket::open(tx.wire, ctx.core->image_sink(), a.dest, params);
        if (!ds)
            return ILinkEncoder::Outcome::Dropped;
        stage_open_.emplace(std::move(*ds));
        cover_file_(tx);
        stage_tick_.bind(
            a.progress ? infra::OptRef<cores::ILoadProgress>{*this}
                       : infra::OptRef<cores::ILoadProgress>{}
        );
        stage_tick_.begin(tx.wire, file ? file->size_bytes : proto::FileSize{});
    } else if (!stage_open_) {
        return drop_stage_(tx);
    }
    if (!bytes.empty() && !drain_payload_(tx.wire, bytes, a.chunk, *file)) {
        cut_stage_(tx);
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!closes)
        return ILinkEncoder::Outcome::Encoded;
    stage_tick_.finish(tx.wire);
    const bool ended = stage_open_->end(tx.wire, ctx.core->image_sink()).has_value();
    stage_open_.reset();
    tx.wire.line().release(LineWindow::File);
    if (!ended)
        return ILinkEncoder::Outcome::Dropped;

    if (proto::sets_region(a)) {
        if (const auto cd = ctx.core->staging_core()) {
            cd->set_region(a.region);
        }
    }
    return ILinkEncoder::Outcome::Encoded;
}

Delivered HeldTransfer::on(
    const proto::LinkOp::StageDiscPayload& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    const auto cd = ctx.core.has_value() ? ctx.core->staging_core()
                                         : infra::OptRef<cores::IStagingCore>{};
    if (!cd)
        return Delivered{ILinkEncoder::Outcome::Dropped, false};
    if (auto r = cd->stage_disc_payload(tx.wire, a); !r) {
        return Delivered{ILinkEncoder::Outcome::Dropped, false};
    }
    return Delivered{ILinkEncoder::Outcome::Encoded, false};
}

Delivered HeldTransfer::on(
    const proto::LinkOp::StageReset&,
    const LinkOpCtx& ctx,
    const TransferCtx&
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    const auto cd = ctx.core.has_value() ? ctx.core->staging_core()
                                         : infra::OptRef<cores::IStagingCore>{};
    if (!cd)
        return Delivered{ILinkEncoder::Outcome::Dropped, false};
    if (auto r = cd->deferred_reset(); !r)
        return Delivered{ILinkEncoder::Outcome::Dropped, false};
    return Delivered{ILinkEncoder::Outcome::Encoded, false};
}

Delivered HeldTransfer::on(
    const proto::LinkOp::SetWideIndex& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    const auto cd = ctx.core.has_value() ? ctx.core->staging_core()
                                         : infra::OptRef<cores::IStagingCore>{};

    if (!cd) {
        return Delivered{ILinkEncoder::Outcome::Dropped, false};
    }
    (void)tx.wire.flush();
    proto::link::SpiFrame frame{tx.wire.port()};
    if (auto r = proto::link::DownloadSession::set_index(frame, a.dest); !r) {
        return Delivered{ILinkEncoder::Outcome::Dropped, false};
    }
    return Delivered{ILinkEncoder::Outcome::Encoded, false};
}

Delivered HeldTransfer::misrouted(
    const proto::LinkOp&,
    const LinkOpCtx&,
    const TransferCtx&
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    ++tally_.link_op_misrouted;
    return Delivered{ILinkEncoder::Outcome::Dropped, false};
}

void HeldTransfer::arm_open_save_(
    infra::OptRef<const InternedFile> file,
    const ILinkTxReader& inbox
) noexcept {
    open_save_.reset();
    if (!file || file->save == proto::FileId{})
        return;
    const infra::OptRef<const InternedFile> save = inbox.file(file->save);
    if (!save) {
        ++tally_.open_save_refusals;
        return;
    }
    open_save_ = OpenSave{.path = file->save.path(), .size = proto::FileSize{save->size_bytes}};
}

void HeldTransfer::announce_open_save(
    infra::OptRef<cores::Core> core,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    if (!open_save_)
        return;
    const OpenSave s = *open_save_;
    open_save_.reset();
    if (!tx.slot_bindings.apply_bind_slot(
            tx.wire.port(),
            proto::SlotIndex{0},
            proto::LinkOp::SlotBind::Mount,
            s.size,
            s.path,
            core
        )) {
        ++tally_.open_save_refusals;
        return;
    }
    ++tally_.open_saves_mounted;
}

void HeldTransfer::before_close(bool remounts_saves, const TransferCtx& tx) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    const infra::OptRef<cores::Core> core = tx.tenancy.core();
    announce_open_save(core, tx);
    if (!remounts_saves || !core)
        return;
    if (const auto channel = core->save_channel())
        tx.slot_bindings.mount_save_channel(
            tx.wire.port(),
            *channel,
            tx.tenancy.poisoned_slots(),
            remounts_saves,
            tx.tally
        );
}

std::optional<Delivered::Edge> HeldTransfer::stream_file_tx_(
    const proto::LinkOp::FileTx& a,
    infra::OptRef<const InternedFile> file,
    cores::Core& current,
    const TransferCtx& tx
) {
    using Phase = proto::LinkOp::FileTxPhase;

    const infra::OptRef<cores::Core> here{current};

    const bool window = a.phase == Phase::WindowOpen || a.phase == Phase::WindowClose;
    const bool opens = a.phase == Phase::Whole
        || a.phase == Phase::Open
        || a.phase == Phase::WindowOpen
        || a.phase == Phase::Empty;
    const bool closes = a.phase == Phase::Whole
        || a.phase == Phase::Close
        || a.phase == Phase::WindowClose
        || a.phase == Phase::Empty;

    if (opens) {
        if (!open_stream_bracket_(a, file, current, tx)) {

            if (file && file->remounts_saves && current.save_channel()) {
                facts_refused_ = false;
                tell_saves_refused_();
            }
            return std::nullopt;
        }
        if (window)
            return Delivered::Edge::None;
    } else if (!ftx_open_) {
        ++tally_.file_tx_piece_drops;
        return std::nullopt;
    }

    if ((a.phase == Phase::Close || a.phase == Phase::WindowClose) && !file) {
        cut_load_(here, tx);
        return Delivered::Edge::None;
    }
    if (!window && a.phase != Phase::Empty) {

        if (!file) {
            ++tally_.file_tx_piece_drops;
            cut_load_(here, tx);
            return std::nullopt;
        }
        const auto taken = ftx_open_->write_taken(tx.wire, file->bytes);
        if (!taken) {
            ++tally_.file_tx_piece_drops;
            cut_load_(here, tx);
            return std::nullopt;
        }

        if (tx.wire.line().core_holds()) {
            ++tally_.file_tx_holds;
            open_save_.reset();
            publish_stream(a.act, true, static_cast<std::uint32_t>(taken->size()));
            return Delivered::Edge::None;
        }
    }
    if (!closes)
        return Delivered::Edge::None;
    return close_stream_bracket_(a, *file, current, tx);
}

bool HeldTransfer::open_stream_bracket_(
    const proto::LinkOp::FileTx& a,
    infra::OptRef<const InternedFile> file,
    cores::Core& current,
    const TransferCtx& tx
) {
    using Phase = proto::LinkOp::FileTxPhase;
    const bool window = a.phase == Phase::WindowOpen || a.phase == Phase::WindowClose;
    if (ftx_open_)
        cut_load_(infra::OptRef<cores::Core>{current}, tx);
    if (!file || (!window && a.phase != Phase::Empty && file->bytes.empty())) {
        if (a.phase != Phase::Whole)
            ++tally_.file_tx_piece_drops;
        if (window)
            publish_window_level(a.act, false, tx);
        return false;
    }

    if (!window) {
        tx.binder.file_progress()
            .arm(tx.wire, *this, a.phase == Phase::Whole ? file->bytes.size() : a.total);
    }
    const auto load = window ? current.window_load() : current.stream_load();
    if (!load) {
        refuse_open_(window, a.act, tx);
        return false;
    }

    const cores::StreamAsk ask{.index = a.wire_index, .path = file->path.view()};
    auto b = cores::StreamLoadBracket::open(
        tx.wire,
        *load,
        current.image_sink(),
        ask,
        window ? cores::StreamLoadKind::Window : cores::StreamLoadKind::Stream,
        window ? a.total : 0
    );
    if (!b) {
        refuse_open_(window, a.act, tx);
        return false;
    }
    ftx_open_.emplace(std::move(*b));
    cover_file_(tx);
    if (!window)
        return true;

    const auto role = current.window_save();
    if (role && window_jobs_.hold_open(*role, a.wire_index.io(), a.act)) {
        return true;
    }
    publish_window_level(a.act, true, tx);
    return true;
}

std::optional<Delivered::Edge> HeldTransfer::close_stream_bracket_(
    const proto::LinkOp::FileTx& a,
    const InternedFile& file,
    cores::Core& current,
    const TransferCtx& tx
) {
    using Phase = proto::LinkOp::FileTxPhase;

    const bool window = a.phase == Phase::WindowClose;

    before_close(file.remounts_saves, tx);
    const std::uint64_t total = a.phase == Phase::Whole ? file.bytes.size() : a.total;
    const cores::StreamLoadKind kind = ftx_open_->kind();
    const cores::StreamLoadEnd
        end = ftx_open_->close(tx.wire, current.image_sink(), proto::FileSize{total}, file.crc);
    ftx_open_.reset();
    tx.wire.line().release(LineWindow::File);
    if (const auto live = live_load_(current, kind))
        live->stream_closed(tx.wire, end);
    settle_saves_(current, end.ok, tx);
    if (!window)
        tx.binder.file_progress().disarm(tx.wire);
    if (!end.ok)
        return std::nullopt;

    if (file.edge != ContentEdge::Companion)
        return after_file_tx(a.wire_index, file.path.view(), file.edge, current, tx);
    return Delivered::Edge::None;
}

void HeldTransfer::refuse_open_(bool window, proto::ActKey act, const TransferCtx& tx) noexcept {
    if (window) {
        publish_window_level(act, false, tx);
    } else {
        tx.binder.file_progress().disarm(tx.wire);
    }
}

Delivered::Edge HeldTransfer::after_file_tx(
    proto::FioIndexByte index,
    std::string_view path,
    ContentEdge edge,
    cores::Core& current,
    const TransferCtx& tx
) {
    TASTY_SEAT_BODY(HeldTransfer);
    ++tally_.downloads_closed;
    last_download_ = index;
    last_tx_bytes_ = current.last_tx_bytes();

    if (tx.bindings.declares_cheats() && edge != ContentEdge::Silent) {
        TxDigest loaded{};
        loaded.gen = tx.bindings.generation();
        loaded.kind = TxDigest::Kind::Load;
        loaded.crc = current.last_tx_crc();
        (void)loaded.path.assign(edge == ContentEdge::ChainEnd ? std::string_view{} : path);
        cheats_.content_loaded(tx.wire, current, loaded);
    }
    machine_.advise(Event::SdActivity{.index = index}, advise_site_);
    return Delivered::Edge::DownloadClosed;
}

void HeldTransfer::publish_window_level(
    proto::ActKey act,
    bool open,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    ftx_level_scratch_.act = act;
    ftx_level_scratch_.open = open;
    ftx_level_scratch_.payload = false;

    if (open && off_link_) {
        ftx_level_scratch_.params = off_link_->params();
        hold_off_link_(tx);
    }
    ftx_level_cell_.publish(ftx_level_scratch_);
}

void HeldTransfer::publish_payload_echo(proto::ActKey act, bool encoded) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    ftx_level_scratch_.act = act;
    ftx_level_scratch_.open = encoded;
    ftx_level_scratch_.payload = true;
    ftx_level_cell_.publish(ftx_level_scratch_);
}

void HeldTransfer::publish_stream(
    proto::ActKey act,
    bool served,
    std::optional<std::uint32_t> held
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    if (!act)
        return;
    ftx_level_scratch_.stream_act = act;
    ftx_level_scratch_.stream_served = served;
    if (held) {
        ftx_level_scratch_.held_act = act;
        ftx_level_scratch_.held_bytes = *held;
    }
    ftx_level_cell_.publish(ftx_level_scratch_);
}

bool HeldTransfer::save_pull_fenced(
    infra::OptRef<cores::Core> current,
    const proto::link::LinkLine& line
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    if (!line.downloading() || !current->save_upload())
        return false;
    ++tally_.save_pulls_fenced;
    return true;
}

infra::OptRef<cores::IStreamLoad> HeldTransfer::live_load_(
    cores::Core& core,
    cores::StreamLoadKind kind
) noexcept {
    return kind == cores::StreamLoadKind::Window ? core.window_load() : core.stream_load();
}

void HeldTransfer::cover_file_(const TransferCtx& tx) noexcept {
    if (tx.wire.line().shut())
        (void)tx.wire.line().claim(LineWindow::File);
}

proto::IImageSink& HeldTransfer::sink_of_(const TransferCtx& tx) const noexcept {
    const infra::OptRef<cores::Core> core = tx.tenancy.core();
    return core ? core->image_sink() : tx.binder.grant_bulk();
}

void HeldTransfer::cut_file_tx_(
    infra::OptRef<cores::Core> current,
    const TransferCtx& tx
) noexcept {
    if (!ftx_open_)
        return;

    const cores::StreamLoadKind kind = ftx_open_->kind();
    const cores::StreamLoadEnd end = ftx_open_->cut(tx.wire, sink_of_(tx));
    ftx_open_.reset();
    tx.wire.line().release(LineWindow::File);
    if (current) {
        if (const auto live = live_load_(*current, kind))
            live->stream_closed(tx.wire, end);
    }
    ++tally_.file_tx_cuts;
    tx.binder.file_progress().disarm(tx.wire);
}

void HeldTransfer::cut_load_(infra::OptRef<cores::Core> current, const TransferCtx& tx) noexcept {
    if (!ftx_open_)
        return;
    cut_file_tx_(current, tx);
    if (current)
        settle_saves_(*current, false, tx);
}

void HeldTransfer::settle_saves_(cores::Core& core, bool landed, const TransferCtx& tx) noexcept {
    const bool refused = std::exchange(facts_refused_, false);
    if (landed && !refused)
        return;
    const auto channel = core.save_channel();
    if (!channel)
        return;
    const auto plan = channel->mount_plan();
    if (!plan || !plan->mounts().empty())
        return;
    tx.slot_bindings
        .mount_save_channel(tx.wire.port(), *channel, tx.tenancy.poisoned_slots(), true, tx.tally);
    tell_saves_refused_();
}

void HeldTransfer::tell_saves_refused_() noexcept {
    ftx_level_scratch_.saves_refused.add();
    ftx_level_cell_.publish(ftx_level_scratch_);
}

Delivered HeldTransfer::off_link_file_tx_(
    const proto::LinkOp::FileTx& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) {
    using Phase = proto::LinkOp::FileTxPhase;
    const infra::OptRef<const InternedFile> file = ctx.tx.file(a.file);
    if (a.phase == Phase::Open || a.phase == Phase::WindowOpen)
        return off_link_open_window_(a, file, *ctx.core, tx);
    if (a.phase != Phase::BeforeClose)
        return off_link_close_(a, file, *ctx.core, tx);

    arm_open_save_(file, ctx.tx);
    before_close(file.has_value() && file->remounts_saves, tx);
    open_save_.reset();
    publish_stream(a.act, true);
    return Delivered{ILinkEncoder::Outcome::Encoded, false};
}

bool HeldTransfer::off_link_takes_queue_(
    infra::OptRef<cores::Core> current,
    const TransferCtx& tx
) noexcept {
    cut_stage_(tx);
    cut_load_(current, tx);
    end_plain_(tx);
    const bool cuts = off_link_.has_value();
    end_off_link_(current, true, tx);
    if (cuts && current)
        settle_saves_(*current, false, tx);
    return tx.wire.take_window(LineWindow::OffLink);
}

Delivered HeldTransfer::off_link_open_window_(
    const proto::LinkOp::FileTx& a,
    infra::OptRef<const InternedFile> file,
    cores::Core& current,
    const TransferCtx& tx
) {
    using Phase = proto::LinkOp::FileTxPhase;
    const bool window = a.phase == Phase::WindowOpen;
    const infra::OptRef<cores::Core> here{current};
    if (!file || !off_link_takes_queue_(here, tx))
        return off_link_refuse_(window, a.act, tx);
    const auto load = window ? current.window_load() : current.stream_load();
    if (!load) {
        tx.wire.line().release(LineWindow::OffLink);
        return off_link_refuse_(window, a.act, tx);
    }
    const cores::StreamAsk ask{.index = a.wire_index, .path = file->path.view()};
    auto w = cores::OffLinkWindow::open(
        *load,
        ask,
        window ? cores::StreamLoadKind::Window : cores::StreamLoadKind::Stream,
        window ? proto::AuxValue{a.total} : proto::AuxValue{}
    );
    if (!w) {
        tx.wire.line().release(LineWindow::OffLink);
        return off_link_refuse_(window, a.act, tx);
    }
    off_link_.emplace(std::move(*w));
    tally_.off_link_windows.add();
    if (window) {

        const auto role = current.window_save();
        if (!(role && window_jobs_.hold_open(*role, a.wire_index.io(), a.act))) {
            publish_window_level(a.act, true, tx);
        }
        return Delivered{ILinkEncoder::Outcome::Encoded, false};
    }
    ftx_level_scratch_.params = off_link_->params();
    hold_off_link_(tx);
    publish_stream(a.act, true);
    return Delivered{ILinkEncoder::Outcome::Encoded, false};
}

Delivered HeldTransfer::off_link_refuse_(bool window, proto::ActKey act, const TransferCtx& tx) {
    ++tally_.file_tx_piece_drops;
    tally_.off_link_refusals.add();
    if (window) {
        publish_window_level(act, false, tx);
    } else {
        publish_stream(act, false);
    }
    return Delivered{ILinkEncoder::Outcome::Dropped, false};
}

Delivered HeldTransfer::off_link_close_(
    const proto::LinkOp::FileTx& a,
    infra::OptRef<const InternedFile> file,
    cores::Core& current,
    const TransferCtx& tx
) {
    using Phase = proto::LinkOp::FileTxPhase;
    const bool window = a.phase == Phase::WindowClose;
    const infra::OptRef<cores::Core> here{current};
    if (!off_link_) {
        ++tally_.file_tx_piece_drops;
        if (!window)
            publish_stream(a.act, false);
        return Delivered{ILinkEncoder::Outcome::Dropped, false};
    }

    if (!file) {
        end_off_link_(here, true, tx);
        settle_saves_(current, false, tx);
        ++tally_.file_tx_cuts;
        if (!window)
            publish_stream(a.act, true);
        return Delivered{ILinkEncoder::Outcome::Encoded, false};
    }
    off_link_->close(
        tx.wire,
        live_load_(current, off_link_->kind()),
        proto::FileSize{a.total},
        file->crc
    );
    end_off_link_(here, false, tx);
    settle_saves_(current, true, tx);

    const Delivered::Edge edge = file->edge != ContentEdge::Companion
        ? after_file_tx(a.wire_index, file->path.view(), file->edge, current, tx)
        : Delivered::Edge::None;
    if (!window)
        publish_stream(a.act, true);
    return Delivered{ILinkEncoder::Outcome::Encoded, false, edge};
}

ILinkEncoder::Outcome HeldTransfer::off_link_stage_payload_(
    const proto::LinkOp::StagePayload& a,
    const LinkOpCtx& ctx,
    const TransferCtx& tx
) noexcept {
    using Phase = proto::LinkOp::StagePhase;
    const bool has_staging = ctx.core.has_value() && ctx.core->staging_core();
    if (!ctx.core.has_value() || (!has_staging && proto::sets_region(a)))
        return drop_stage_(tx);
    if (a.phase == Phase::Open) {

        const infra::OptRef<const InternedFile> file = ctx.tx.file(a.payload);
        if (!file || !off_link_takes_queue_(ctx.core, tx)) {
            tally_.off_link_refusals.add();
            return drop_stage_(tx);
        }
        const proto::SessionParams own{.aux = proto::AuxValue{file->aux}, .ext = file->ext.view()};
        ftx_level_scratch_.params = proto::link::FioOpen::of(a.dest, own);
        off_link_stage_ = a.dest;
        hold_off_link_(tx);
        tally_.off_link_windows.add();
        return ILinkEncoder::Outcome::Encoded;
    }
    if (!off_link_stage_)
        return drop_stage_(tx);

    const bool cut = a.payload == proto::FileId{};
    end_off_link_(ctx.core, cut, tx);
    if (cut) {
        ++tally_.stage_cuts;
        return ILinkEncoder::Outcome::Encoded;
    }
    if (proto::sets_region(a)) {
        if (const auto cd = ctx.core->staging_core())
            cd->set_region(a.region);
    }
    return ILinkEncoder::Outcome::Encoded;
}

void HeldTransfer::end_off_link_(
    infra::OptRef<cores::Core> current,
    bool cut,
    const TransferCtx& tx
) noexcept {
    if (!off_link_open_())
        return;
    if (cut && off_link_ && current)
        off_link_->cut(tx.wire, live_load_(*current, off_link_->kind()));
    if (cut)
        tally_.off_link_cuts.add();
    off_link_.reset();
    off_link_stage_.reset();

    if (tx.frames)
        tx.frames->resume();
    tx.wire.line().release(LineWindow::OffLink);
}

void HeldTransfer::hold_off_link_(const TransferCtx& tx) noexcept {
    tx.wire.line().grip();
    if (tx.frames)
        tx.frames->suspend();
}

ILinkEncoder::Outcome HeldTransfer::stage_copy_(
    const proto::LinkOp::StagePayload& a,
    std::span<const std::uint8_t> bytes,
    const TransferCtx& tx
) noexcept {
    cut_stage_(tx);
    const std::size_t n = bytes.size() / sizeof(hal::LinkWord);
    if (proto::sets_region(a) || a.copy_word > n || n > kCopyWordsMax) {
        return ILinkEncoder::Outcome::Dropped;
    }
    std::array<hal::LinkWord, kCopyWordsMax> w{};

    for (std::size_t i = 0; i < n; ++i) {
        w[i] = hal::LinkWord::load_le(
            bytes.subspan(i * sizeof(hal::LinkWord)).first<sizeof(hal::LinkWord)>()
        );
    }
    if (!tx.wire.take_window(LineWindow::Copy))
        return ILinkEncoder::Outcome::Dropped;
    auto ds = proto::link::DownloadSession::begin(tx.wire.port(), a.dest);
    tx.wire.line().note(tx.wire.port(), Word::Download);
    if (!ds) {
        tx.wire.line().release(LineWindow::Copy);
        return ILinkEncoder::Outcome::Dropped;
    }
    const auto posted = ds->post(tx.wire.port(), std::span(w).first(a.copy_word));
    tx.wire.line().note(tx.wire.port(), Word::Download);
    if (!posted) {
        (void)ds->end(tx.wire.port());
        tx.wire.line().release(LineWindow::Copy);
        return ILinkEncoder::Outcome::Dropped;
    }
    copy_tail_n_ = static_cast<std::uint8_t>(n - a.copy_word);
    for (std::size_t i = 0; i < copy_tail_n_; ++i)
        copy_tail_[i] = w[a.copy_word + i];
    copy_act_ = a.act.widen();
    copy_ds_.emplace(std::move(*ds));
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome HeldTransfer::stage_length_(
    const proto::LinkOp::StagePayload& a,
    const InternedFile& file,
    const TransferCtx& tx
) noexcept {
    cut_stage_(tx);
    if (!tx.wire.take_window(LineWindow::File))
        return ILinkEncoder::Outcome::Dropped;
    proto::SessionParams params{.aux = proto::AuxValue{file.aux}, .ext = file.ext.view()};
    auto ds = proto::link::DownloadSession::begin(tx.wire.port(), a.dest, params);
    if (!ds) {
        tx.wire.line().note(tx.wire.port(), Word::Download);
        tx.wire.line().release(LineWindow::File);
        return ILinkEncoder::Outcome::Dropped;
    }
    const auto closed = ds->end_or_post(tx.wire.port());
    tx.wire.line().release(LineWindow::File);
    tx.wire.line().note(tx.wire.port(), Word::Download);
    if (!closed)
        return ILinkEncoder::Outcome::Dropped;
    if (!*closed)
        length_act_ = a.act.widen();
    return ILinkEncoder::Outcome::Encoded;
}

void HeldTransfer::end_length_(bool ok, const TransferCtx& tx) noexcept {
    if (!length_act_)
        return;
    publish_payload_echo(length_act_, ok);
    if (!ok)
        tx.tally.link_op_drops.add();
    length_act_ = {};
}

bool HeldTransfer::hold_wire(bool park_asked, const TransferCtx& tx) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    proto::link::LinkLine& line = tx.wire.line();
    if (!line.busy())
        return false;

    if (line.word() == Word::MemorySize)
        return true;

    if (line.window() == LineWindow::Cheats)
        return hold_cheat_feed_(park_asked, tx);
    if (line.window() == LineWindow::PlainDat) {

        if (park_asked) {
            end_plain_(tx);
            ++tally_.file_tx_hold_abandons;
            return false;
        }
        ++tally_.file_tx_held_rounds;
        return true;
    }

    if (line.off_link_alone()) {
        tally_.off_link_rounds.add();
        return true;
    }
    if (line.window() != LineWindow::Copy) {

        if (park_asked) {
            line.drop(tx.wire.port());
            ++tally_.file_tx_hold_abandons;
            end_length_(false, tx);
            return line.busy();
        }
        const auto done = line.look(tx.wire.port());
        if (done && !*done) {
            ++tally_.file_tx_held_rounds;
            return true;
        }
        end_length_(done.has_value(), tx);

        const auto closed = tx.wire.close_late();
        if (!closed)
            tx.tally.last_error = closed.error();
        if (closed && *closed)
            tally_.late_closes.add();
        return line.busy();
    }
    if (park_asked) {
        copy_ds_->abandon(tx.wire.port());
        line.note(tx.wire.port(), Word::Download);
        end_copy_(false, tx);
        return false;
    }
    const auto done = copy_ds_->settle(tx.wire.port(), std::span(copy_tail_).first(copy_tail_n_));
    line.note(tx.wire.port(), Word::Download);
    if (done && !*done) {
        ++tally_.copy_held_rounds;
        return true;
    }
    const bool ended = copy_ds_->end(tx.wire.port()).has_value();
    end_copy_(done.has_value() && ended, tx);
    return false;
}

bool HeldTransfer::hold_cheat_feed_(bool park_asked, const TransferCtx& tx) noexcept {
    proto::link::LinkLine& line = tx.wire.line();
    if (park_asked) {
        cheats_.abandon_feed(tx.wire);
        tally_.cheat_hold_abandons.add();
        return false;
    }
    if (line.core_holds()) {
        const auto done = line.look(tx.wire.port());
        if (done && !*done) {
            tally_.cheat_held_rounds.add();
            return true;
        }
        if (!done) {
            cheats_.abandon_feed(tx.wire);
            tally_.cheat_hold_abandons.add();
            return false;
        }
    }
    cheats_.resume_feed(tx.wire);
    return line.busy();
}

void HeldTransfer::end_copy_(bool ok, const TransferCtx& tx) noexcept {
    copy_ds_.reset();
    tx.wire.line().release(LineWindow::Copy);
    if (copy_act_)
        publish_payload_echo(copy_act_, ok);
    if (!ok)
        tx.tally.link_op_drops.add();
    copy_act_ = {};
    copy_tail_n_ = 0;
}

void HeldTransfer::cut_all(const TransferCtx& tx) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    proto::link::LinkLine& line = tx.wire.line();

    if (copy_ds_) {
        copy_ds_->abandon(tx.wire.port());
        line.note(tx.wire.port(), Word::Download);
        end_copy_(false, tx);
    }

    if (line.window() == LineWindow::Cheats) {
        cheats_.abandon_feed(tx.wire);
        tally_.cheat_hold_abandons.add();
    }

    line.note(tx.wire.port(), Word::Download);
    if (line.word() == Word::Download) {
        line.drop(tx.wire.port());
        ++tally_.file_tx_hold_abandons;
    }
    end_length_(false, tx);

    cut_file_tx_(tx.tenancy.core(), tx);
    facts_refused_ = false;
    cut_stage_(tx);
    end_plain_(tx);
    end_off_link_(tx.tenancy.core(), true, tx);
    window_jobs_.forget_held();
}

bool HeldTransfer::drain_payload_(
    proto::link::Wire& wire,
    std::span<const std::uint8_t> bytes,
    std::uint16_t chunk_bytes,
    const InternedFile& from
) noexcept {
    const auto chunk = static_cast<std::size_t>(chunk_bytes);
    if (chunk == 0)
        return stage_open_->write(wire, bytes).has_value();
    std::size_t off = 0;
    while (off < bytes.size()) {
        const std::size_t n = std::min(chunk, bytes.size() - off);
        if (auto w = stage_open_->write(wire, bytes.subspan(off, n)); !w)
            return false;
        off += n;
        stage_tick_.advance(wire, from.offset - proto::kFileStart + proto::FileSize{off});
    }
    return true;
}

ILinkEncoder::Outcome HeldTransfer::drop_stage_(const TransferCtx& tx) noexcept {
    ++tally_.stage_drops;
    cut_stage_(tx);
    return ILinkEncoder::Outcome::Dropped;
}

bool HeldTransfer::stage_fits_round_(hal::Width width, std::size_t bytes) noexcept {
    const std::size_t words = hal::words(width, bytes);
    return words <= proto::link::tightest_load_budget_words();
}

bool HeldTransfer::admit_whole_(
    const InternedFile& file,
    const LinkOpCtx& ctx,
    hal::Width width
) noexcept {
    if (stage_fits_round_(width, file.bytes.size()))
        return true;
    if (!CoreLoading::loading(ctx.loading)) {
        tally_.whole_refusals.add();
        return false;
    }
    tally_.whole_load_rounds.add();
    if (ctx.peers && (!ctx.peers->ui.drained() || !ctx.peers->input.drained()))
        tally_.whole_load_contended.add();
    return true;
}

ILinkEncoder::Outcome HeldTransfer::drop_plain_(const TransferCtx& tx) noexcept {
    ++tally_.stage_drops;
    end_plain_(tx);
    return ILinkEncoder::Outcome::Dropped;
}

void HeldTransfer::end_plain_(const TransferCtx& tx) noexcept {
    if (!plain_ds_)
        return;
    (void)plain_ds_->end(tx.wire.port());
    plain_ds_.reset();
    tx.wire.line().release(LineWindow::Plain);
}

void HeldTransfer::cut_stage_(const TransferCtx& tx) noexcept {
    if (!stage_open_)
        return;
    (void)stage_open_->end(tx.wire, sink_of_(tx));
    stage_open_.reset();
    tx.wire.line().release(LineWindow::File);
    ++tally_.stage_cuts;
    stage_tick_.finish(tx.wire);
}

void HeldTransfer::on_load_progress(proto::link::Wire& wire, cores::Progress progress) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);

    machine_.advise(Event::ProgressUpdate{.progress = progress}, advise_site_);

    if (wire.line().core_holds())
        return;

    const bool done = progress.dismisses();

    if (!done && !osd_.opened_by(OsdWire::ShowOwner::Bar) && !osd_.lit()) {
        (void)osd_.show_as(wire.port(), proto::LinkOp::OsdShow::Overlay, OsdWire::ShowOwner::Bar);
    } else if (done) {
        (void)osd_.release(wire.port(), OsdWire::ShowOwner::Bar);
    }

    for (proto::OsdRow r{}; proto::OsdSurface::kMaxRows.covers(r) && osd_.flush_one(wire.port());
         r += proto::kOneOsdRow) {
    }
}

Delivered HeldTransfer::on(
    const proto::LinkOp::FileTx& a,
    const LinkOpCtx&,
    AnswerOnly,
    const TransferCtx& tx
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);
    using Phase = proto::LinkOp::FileTxPhase;

    if (a.phase == Phase::WindowOpen) {
        publish_window_level(a.act, false, tx);
    } else if (a.phase != Phase::WindowClose) {
        publish_stream(a.act, false);
    }

    return Delivered{
        ILinkEncoder::Outcome::Dropped,
        a.phase != Phase::Whole && a.phase != Phase::Empty
    };
}

Delivered HeldTransfer::on(
    const proto::LinkOp::StagePayload& a,
    const LinkOpCtx&,
    AnswerOnly,
    const TransferCtx&
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);

    echo_payload_act_(a, false);
    return Delivered{
        ILinkEncoder::Outcome::Dropped,
        a.payload != proto::FileId{} && a.copy_word == 0
    };
}

Delivered HeldTransfer::misrouted(
    const proto::LinkOp&,
    const LinkOpCtx&,
    AnswerOnly,
    const TransferCtx&
) noexcept {
    TASTY_SEAT_BODY(HeldTransfer);

    return Delivered{ILinkEncoder::Outcome::Dropped, false};
}

static_assert(LinkOpAnswerSink<HeldTransfer>);

}
