// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/block_slots.h"

#include "hal/disk_lamp.h"
#include "infra/message_sum.h"
#include "infra/run.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "proto/save_slot_rule.h"
#include "proto/link/spi_frame.h"
#include "proto/link_frame.h"
#include "hal/selected.h"
#include "proto/storage_completion_dispatch.h"
#include "proto/uio_opcodes.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <utility>
#include <variant>

namespace mister::proto::link {

namespace {

enum : std::uint8_t { kFillByte = 0xFF };

constexpr std::array<std::uint8_t, kBlockStagingBytes> kZeroPage{};
constexpr std::array<std::uint8_t, kBlockStagingBytes> kFfPage = [] {
    std::array<std::uint8_t, kBlockStagingBytes> a{};
    a.fill(kFillByte);
    return a;
}();

constexpr std::int64_t kMaxLateUs = std::numeric_limits<std::uint32_t>::max();

[[nodiscard]] Error submit_refusal(Errc code, SlotIndex slot) noexcept {
    return slot.refusal(code, ERR_SITE());
}

struct CreditRow {
    StorageRequest::Kind kind;
    std::chrono::nanoseconds bound;
    infra::Tally BlockSlots::Diagnostics::* expiry;
    bool owes_answer;
};

constexpr std::chrono::nanoseconds kAnswer{BlockSlots::kAnswerDeadlineNs};
constexpr std::chrono::nanoseconds kPrefetch{BlockSlots::kPrefetchDeadlineNs};
constexpr std::chrono::nanoseconds kStaging{BlockSlots::kStagingDeadlineNs};
constexpr std::array<CreditRow, infra::ordinal(StorageRequest::Kind::kCount)> kCreditRows{{
    {StorageRequest::Kind::Fetch, kAnswer, &BlockSlots::Diagnostics::answer_expiries, true},
    {StorageRequest::Kind::ReadAhead,
     kPrefetch,
     &BlockSlots::Diagnostics::prefetch_expiries,
     false},
    {StorageRequest::Kind::Write, kAnswer, &BlockSlots::Diagnostics::write_failures, false},
    {StorageRequest::Kind::Create, kAnswer, &BlockSlots::Diagnostics::write_failures, false},
    {StorageRequest::Kind::Flush, kStaging, nullptr, false},
    {StorageRequest::Kind::Attach, kStaging, &BlockSlots::Diagnostics::staging_expiries, false},
    {StorageRequest::Kind::Detach, kStaging, &BlockSlots::Diagnostics::staging_expiries, false},
}};
static_assert(
    infra::rows_are_ordinal(kCreditRows),
    "one row per StorageRequest::Kind, in enumerator order"
);

[[nodiscard]] constexpr std::chrono::nanoseconds bound_of(StorageRequest::Kind k) noexcept {
    return kCreditRows[infra::ordinal(k)].bound;
}

}

BlockSlots::BlockSlots(Wiring w) noexcept
    : chan_(w.channel),
      clock_(w.clock),
      source_(w.source),
      lamp_(w.lamp) {}

Ex<void> BlockSlots::announce(
    hal::ISpiTransport& link,
    SlotIndex slot,
    FileSize size_bytes,
    bool writable
) {
    if (auto r = block_poll_.send_config(link); !r)
        return r;

    SpiFrame frame{link};
    if (auto r = frame.begin(UioOp::SetSdInfo); !r)
        return r;

    const hal::Width framing = link.io_version() != hal::IoVersion{0} ? hal::Width::Word
                                                                      : hal::Width::Byte;
    if (auto r = emit_size_words(size_bytes, frame, framing); !r)
        return r;
    if (auto r = frame.end(); !r)
        return r;

    if (slot > kLastAnnounceableSlot) {
        diag_.unencodable_announce.add();
        return std::unexpected(slot.refusal(Errc::negotiation, ERR_SITE()));
    }
    const SdStatParameter parm = SdStatParameter::of(slot, writable);
    if (auto r = frame.begin(UioOp::SetSdStat); !r)
        return r;
    if (auto r = frame.word(parm.wire_word()); !r)
        return r;
    return frame.end();
}

Ex<void> BlockSlots::announce_bare(hal::ISpiTransport& link, SlotIndex slot) {
    if (slot > kLastAnnounceableSlot) {
        diag_.unencodable_announce.add();
        return std::unexpected(slot.refusal(Errc::negotiation, ERR_SITE()));
    }

    constexpr SlotAttributes kControl{.writable = true, .mount = MountClass::Image};
    mount_row_(slot, kControl, MountSizes{}, PathId{});
    SpiFrame frame{link};
    if (auto r = frame.begin(UioOp::SetSdStat); !r)
        return r;
    if (auto r = frame.word(SdStatParameter::of(slot, false).wire_word()); !r)
        return r;
    return frame.end();
}

void BlockSlots::mount_row_(
    SlotIndex slot,
    const SlotAttributes& attr,
    MountSizes sizes,
    PathId path_id
) noexcept {
    Slot& s = records_[slot].slot;
    s.state = Slot::State::Mounted;
    s.block_size = BlockSize{kDefaultBlockBytes};
    s.size_bytes = sizes.size_bytes;
    s.file_bytes = sizes.file_bytes;
    s.path_id = path_id;
    s.writable = attr.writable;
    s.growable = attr.growable;
    s.deferred_create = attr.deferred_create;
    s.mount = attr.mount;
    s.track = attr.track;
    s.read_run = FileSize{};
}

Ex<void> BlockSlots::mount(
    hal::ISpiTransport& link,
    SlotIndex slot,
    FileSize size_bytes,
    PathId path_id,
    IBlockRoles& roles
) {
    if (!slot.below<kBlockSlots>()) {
        return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
    }

    const infra::OptRef<IImageSource> src = source_of_(backing_(roles, slot));
    const SlotAttributes attr = src ? src->attributes(slot) : SlotAttributes{};

    FileSize file_bytes = size_bytes;
    FileSize extent = size_bytes;
    if (attr.deferred_create) {
        file_bytes = FileSize{0};
        extent = FileSize{0};
    } else if (attr.channel_bytes != 0) {
        extent = FileSize{attr.channel_bytes};
    }
    const MountSizes sizes{.file_bytes = file_bytes, .size_bytes = extent};
    mount_row_(slot, attr, sizes, path_id);

    drop_(slot);

    return announce(link, slot, size_bytes, attr.writable);
}

Ex<void> BlockSlots::unmount(hal::ISpiTransport& link, SlotIndex slot) {
    if (!slot.below<kBlockSlots>()) {
        return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
    }

    records_[slot].slot = Slot{};
    drop_(slot);
    return announce(link, slot, FileSize{0}, false);
}

Ex<void> BlockSlots::install_disc(SlotIndex slot, FileSize size_bytes, IBlockRoles& roles) {
    if (!slot.below<kBlockSlots>()) {
        return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
    }
    if (size_bytes.empty()) {
        records_[slot].slot = Slot{};
    } else {
        const infra::OptRef<IImageSource> src = source_of_(backing_(roles, slot));
        const SlotAttributes attr = src ? src->attributes(slot) : SlotAttributes{};

        const MountSizes sizes{.file_bytes = size_bytes, .size_bytes = size_bytes};
        mount_row_(slot, attr, sizes, PathId{});
    }

    drop_(slot);
    return {};
}

void BlockSlots::change_disc(SlotIndex slot) noexcept {
    TASTY_SEAT_BODY(BlockSlots);
    if (!slot.below<kBlockSlots>())
        return;
    Slot& s = records_[slot].slot;
    if (s.state != Slot::State::Mounted)
        return;
    s.state = Slot::State::Changing;
    drop_(slot);
}

const BlockSlots::Slot& BlockSlots::slot(SlotIndex i) const {
    if (!i.below<kBlockSlots>()) {
        fatal(i.refusal(Errc::slot_range, ERR_SITE()), "block slot index");
    }
    return records_[i].slot;
}

void BlockSlots::invalidate_all() noexcept {
    for (std::uint8_t i = 0; i < kBlockSlots; ++i)
        drop_(SlotIndex{i});
}

void BlockSlots::drop_(SlotIndex slot) noexcept {
    records_[slot].epoch = records_[slot].epoch.next();
    end_window_(slot);
    records_[slot].change_due.reset();
}

void BlockSlots::end_window_(SlotIndex slot) noexcept {
    if (chan_)
        chan_->install(slot, ResidentWindow{});
}

os::RawMonotonicClock::time_point BlockSlots::now_at_() const noexcept {
    return clock_ ? clock_->now() : os::RawMonotonicClock::time_point{};
}

void BlockSlots::note_answer_wait_(std::chrono::nanoseconds waited) noexcept {
    if (waited <= kLateAnswerNs)
        return;
    diag_.late_answers.add();
    const std::int64_t us = std::min<std::int64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(waited).count(),
        kMaxLateUs
    );
    late_max_us_ = std::max(late_max_us_, static_cast<std::uint32_t>(us));
}

BlockSlots::Gate BlockSlots::gate_(SlotIndex slot, os::RawMonotonicClock::time_point now) noexcept {
    if (!chan_)
        return Gate::Open;
    const IStorageChannel::HandsOut out = chan_->hands_out();
    SlotRecord& r = records_[slot];
    const bool clocked = clock_.has_value();
    if (out.ctl.contains(slot) && r.ctl.phase == SlotRecord::Credit::Phase::Live) {
        if (!clocked || !r.ctl.overdue(now))
            return Gate::Defer;
        expire_(r.ctl);
    }
    if (out.data.contains(slot)) {
        SlotRecord::Credit& c = r.data;
        if (c.phase == SlotRecord::Credit::Phase::Live) {
            if (!clocked || !c.overdue(now))
                return Gate::Defer;
            expire_(c);
        }

        if (!clocked || !c.due.has_value() || now >= c.due->at())
            return Gate::Substitute;
        return Gate::Defer;
    }
    return Gate::Open;
}

void BlockSlots::expire_(SlotRecord::Credit& c) noexcept {
    const CreditRow& row = kCreditRows[infra::ordinal(c.kind)];
    if (row.expiry != nullptr)
        (diag_.*(row.expiry)).add();

    if (row.owes_answer)
        note_answer_wait_(row.bound);
    c.phase = SlotRecord::Credit::Phase::Expired;
}

bool BlockSlots::slot_busy(SlotIndex slot) const noexcept {
    if (!chan_ || !slot.below<kBlockSlots>())
        return false;
    const IStorageChannel::HandsOut out = chan_->hands_out();
    const SlotRecord& r = records_[slot];
    return (out.data.contains(slot) && r.data.phase == SlotRecord::Credit::Phase::Live)
        || (out.ctl.contains(slot) && r.ctl.phase == SlotRecord::Credit::Phase::Live);
}

std::optional<StorageSeq> BlockSlots::submit_(const StorageRequest& r) noexcept {
    const std::optional<StorageSeq> seq = chan_->submit(r);
    if (seq)
        next_seq_ = seq->next();
    return seq;
}

bool BlockSlots::submit_fetch(
    SlotIndex slot,
    Lba base,
    BlockSize block_size,
    bool answer_owed,
    const BlockBacking& backing,
    WindowPolicy policy
) noexcept {
    const Slot& s = records_[slot].slot;
    if (s.state != Slot::State::Mounted)
        return false;

    if (s.size_bytes.empty() && !s.deferred_create && policy != WindowPolicy::Extentless)
        return false;
    if (!chan_ || !source_of_(backing))
        return false;

    const StorageRequest::Kind kind = answer_owed ? StorageRequest::Kind::Fetch
                                                  : StorageRequest::Kind::ReadAhead;
    const std::optional<StorageSeq> seq = answer_owed
        ? submit_(
              infra::make<StorageRequest>(
                  StorageRequest::Fetch{.base = base, .block_size = block_size},
                  request_head_(slot, backing)
              )
          )
        : submit_(
              infra::make<StorageRequest>(
                  StorageRequest::ReadAhead{.base = base, .block_size = block_size},
                  request_head_(slot, backing)
              )
          );
    if (!seq)
        return false;
    credit_data_(slot, kind);
    return true;
}

StorageRequest::Head BlockSlots::request_head_(
    SlotIndex slot,
    const BlockBacking& backing
) const noexcept {
    StorageRequest::Head h{next_seq_, slot, ImageTag{}, {}};
    if (const auto src = source_of_(backing))
        h.tag = src->request_tag(slot);
    return h;
}

bool BlockSlots::submit_create(
    SlotIndex slot,
    std::uint32_t len,
    const BlockBacking& backing
) noexcept {
    if (!chan_)
        return false;
    const std::optional<StorageSeq> seq = submit_(
        infra::make<StorageRequest>(
            StorageRequest::Create{.bytes = len},
            request_head_(slot, backing)
        )
    );
    if (!seq)
        return false;
    credit_data_(slot, StorageRequest::Kind::Create);
    return true;
}

bool BlockSlots::submit_write(
    SlotIndex slot,
    const SaveSlotRule::Write& w,
    const BlockBacking& backing
) noexcept {
    if (!chan_)
        return false;
    const std::optional<StorageSeq> seq = submit_(
        infra::make<StorageRequest>(
            StorageRequest::Write{.offset = w.offset, .bytes = w.len},
            request_head_(slot, backing)
        )
    );
    if (!seq)
        return false;
    credit_data_(slot, StorageRequest::Kind::Write);
    return true;
}

void BlockSlots::credit_data_(SlotIndex slot, StorageRequest::Kind kind) noexcept {
    records_[slot].data = SlotRecord::Credit{
        .kind = kind,
        .epoch = records_[slot].epoch,
        .due = due_after(now_at_(), bound_of(kind)),
        .phase = SlotRecord::Credit::Phase::Live
    };
    if (lamp_)
        lamp_->note();
}

bool BlockSlots::submit_track_fetch_(
    SlotIndex slot,
    const TrackShape::Ask& ask,
    const BlockBacking& backing
) noexcept {
    const Slot& s = records_[slot].slot;
    if (s.state != Slot::State::Mounted)
        return false;
    if (!chan_ || !source_of_(backing))
        return false;
    const std::optional<StorageSeq> seq = submit_(
        infra::make<StorageRequest>(
            StorageRequest::Fetch{
                .base = ask.word,
                .block_size = s.track.unit,
                .units = ask.units,
                .space = ImageSpace::Track
            },
            request_head_(slot, backing)
        )
    );
    if (!seq)
        return false;
    credit_data_(slot, StorageRequest::Kind::Fetch);
    return true;
}

bool BlockSlots::submit_track_write_(
    SlotIndex slot,
    const TrackShape::Ask& ask,
    const BlockBacking& backing
) noexcept {
    if (!chan_)
        return false;
    const TrackShape& shape = records_[slot].slot.track;
    const std::optional<StorageSeq> seq = submit_(
        infra::make<StorageRequest>(
            StorageRequest::Write{
                .offset = TrackShape::written_word(ask),
                .bytes = shape.unit.window_bytes(ask.units),
                .space = ImageSpace::Track
            },
            request_head_(slot, backing)
        )
    );
    if (!seq)
        return false;
    credit_data_(slot, StorageRequest::Kind::Write);
    return true;
}

Ex<void> BlockSlots::submit_attach(SlotIndex slot, IBlockRoles& roles) noexcept {
    if (!slot.below<kBlockSlots>())
        return std::unexpected(submit_refusal(Errc::slot_range, slot));
    if (!chan_)
        return std::unexpected(submit_refusal(Errc::seat_absent, slot));
    if (slot_busy(slot))
        return std::unexpected(submit_refusal(Errc::busy, slot));

    const BlockBacking backing = backing_(roles, slot);
    const infra::OptRef<IImageSource> src = source_of_(backing);
    const SlotAttributes attr = src ? src->attributes(slot) : SlotAttributes{};
    return submit_lifecycle_(
        slot,
        infra::make<StorageRequest>(
            StorageRequest::Attach{.mount = attr.mount},
            request_head_(slot, backing)
        )
    );
}

Ex<void> BlockSlots::submit_detach(SlotIndex slot, IBlockRoles& roles) noexcept {
    if (!slot.below<kBlockSlots>())
        return std::unexpected(submit_refusal(Errc::slot_range, slot));
    if (!chan_)
        return std::unexpected(submit_refusal(Errc::seat_absent, slot));
    if (slot_busy(slot))
        return std::unexpected(submit_refusal(Errc::busy, slot));
    return submit_lifecycle_(
        slot,
        infra::make<StorageRequest>(
            StorageRequest::Detach{},
            request_head_(slot, backing_(roles, slot))
        )
    );
}

Ex<void> BlockSlots::submit_lifecycle_(SlotIndex slot, const StorageRequest& r) noexcept {
    const std::optional<StorageSeq> seq = submit_(r);
    if (!seq)
        return std::unexpected(submit_refusal(Errc::would_block, slot));

    const StorageRequest::Kind kind = infra::kind_of(r);
    records_[slot].ctl = SlotRecord::Credit{
        .kind = kind,
        .epoch = records_[slot].epoch,
        .due = due_after(now_at_(), bound_of(kind)),
        .phase = SlotRecord::Credit::Phase::Live
    };
    return {};
}

static_assert(StorageCompletionSink<BlockSlots, IBlockRoles>);

std::optional<SlotIndex> BlockSlots::slot_of_(const StorageCompletion::Head& h) noexcept {
    if (h.slot.below<kBlockSlots>())
        return h.slot;
    diag_.stale_completions.add();
    return std::nullopt;
}

void BlockSlots::on(
    const StorageCompletion::Fetch&,
    const StorageCompletion::Head& h,
    IBlockRoles&
) noexcept {
    const auto at = slot_of_(h);
    if (!at)
        return;
    const SlotIndex slot = *at;
    SlotRecord& r = records_[slot];
    if (r.data.stale(r.epoch)) {
        diag_.stale_completions.add();
        chan_->install(slot, ResidentWindow{});
        return;
    }
    if (h.status != StorageStatus::Ok)
        diag_.last_fetch_fault = h.fault;
    const CreditRow& row = kCreditRows[infra::ordinal(r.data.kind)];

    if (row.owes_answer)
        note_answer_wait_(
            now_at_() - (r.data.due.value_or(os::Deadline::immediate()).at() - row.bound)
        );
}

void BlockSlots::on(
    const StorageCompletion::ReadAhead&,
    const StorageCompletion::Head& h,
    IBlockRoles&
) noexcept {
    const auto at = slot_of_(h);
    if (!at)
        return;
    const SlotIndex slot = *at;
    if (records_[slot].data.stale(records_[slot].epoch)) {
        diag_.stale_completions.add();
        chan_->install(slot, ResidentWindow{});
        return;
    }
    if (h.status != StorageStatus::Ok)
        diag_.last_fetch_fault = h.fault;
}

void BlockSlots::on(
    const StorageCompletion::Write& a,
    const StorageCompletion::Head& h,
    IBlockRoles&
) noexcept {
    const auto at = slot_of_(h);
    if (!at)
        return;
    const SlotIndex slot = *at;
    if (records_[slot].data.stale(records_[slot].epoch)) {

        diag_.stale_completions.add();
        return;
    }
    Slot& s = records_[slot].slot;
    if (h.status == StorageStatus::Ok) {

        if (a.end > s.size_bytes)
            s.size_bytes = a.end;
    } else {
        diag_.write_failures.add();
        diag_.last_write_fault = h.fault;
    }
}

void BlockSlots::on(
    const StorageCompletion::Create& a,
    const StorageCompletion::Head& h,
    IBlockRoles&
) noexcept {
    const auto at = slot_of_(h);
    if (!at)
        return;
    const SlotIndex slot = *at;
    if (records_[slot].data.stale(records_[slot].epoch)) {
        diag_.stale_completions.add();
        return;
    }
    Slot& s = records_[slot].slot;
    if (h.status == StorageStatus::Ok) {
        s.size_bytes = FileSize{a.size};
        s.file_bytes = FileSize{a.size};
        s.deferred_create = false;
    } else {
        diag_.write_failures.add();
        diag_.last_write_fault = h.fault;
    }
}

void BlockSlots::on(
    const StorageCompletion::Flush&,
    const StorageCompletion::Head& h,
    IBlockRoles&
) noexcept {
    const auto at = slot_of_(h);
    if (!at)
        return;
    diag_.stale_completions.add();
}

void BlockSlots::on(
    const StorageCompletion::Attach& a,
    const StorageCompletion::Head& h,
    IBlockRoles& roles
) noexcept {
    const auto at = slot_of_(h);
    if (!at)
        return;
    const SlotIndex slot = *at;
    if (const auto src = source_of_(backing_(roles, slot))) {
        const bool ok = h.status == StorageStatus::Ok;
        src->note_track_shape(slot, ok ? a.track : TrackShape{});
        src->note_media_access(slot, ok ? a.access : MediaAccess::ReadWrite);
        src->note_attached(slot, ok, ok ? a.size : FileSize{});
    }
    if (records_[slot].ctl.stale(records_[slot].epoch))
        diag_.stale_completions.add();
}

void BlockSlots::on(
    const StorageCompletion::Detach&,
    const StorageCompletion::Head& h,
    IBlockRoles& roles
) noexcept {
    const auto at = slot_of_(h);
    if (!at)
        return;
    const SlotIndex slot = *at;
    if (const auto src = source_of_(backing_(roles, slot)))
        src->note_detached(slot);
    if (records_[slot].ctl.stale(records_[slot].epoch))
        diag_.stale_completions.add();
}

void BlockSlots::misrouted(const StorageCompletion&, IBlockRoles&) noexcept {
    TASTY_SEAT_BODY(BlockSlots);
    diag_.stale_completions.add();
}

unsigned BlockSlots::install_completions(IBlockRoles& roles) noexcept {
    if (!chan_)
        return 0;
    unsigned n = 0;

    while (const auto c = chan_->reap()) {
        ++n;
        infra::dispatch<StorageCompletionRoutes>(*c, *this, roles);
    }

    if (!clock_.has_value())
        return n;
    const os::RawMonotonicClock::time_point now = now_at_();
    const IStorageChannel::HandsOut out = chan_->hands_out();
    for (std::uint8_t i = 0; i < kBlockSlots; ++i) {
        const SlotIndex slot{i};
        SlotRecord& r = records_[slot];
        if (out.data.contains(slot)
            && r.data.phase == SlotRecord::Credit::Phase::Live
            && r.data.overdue(now)) {
            expire_(r.data);
        }
        if (out.ctl.contains(slot)
            && r.ctl.phase == SlotRecord::Credit::Phase::Live
            && r.ctl.overdue(now)) {
            expire_(r.ctl);
        }
    }
    return n;
}

std::span<const std::uint8_t> BlockSlots::substitute_(
    SlotIndex slot,
    Lba lba,
    const BlockBacking& backing
) {
    if (!chan_)
        return {};
    if (!records_[slot].slot.deferred_create)
        return kZeroPage;
    const infra::OptRef<IImageSource> src = source_of_(backing);
    if (src && src->fill_blank(slot, lba, blank_page_))
        return blank_page_;
    return kFfPage;
}

[[nodiscard]] Ex<void> BlockSlots::emit_read_data_phase_(
    hal::ISpiTransport& link,
    SlotIndex slot,
    std::span<const std::uint8_t> serve,
    std::size_t offset,
    FileSize nbytes,
    SectorAck ack,
    BlockCount blks,
    bool count_blocks
) {
    hal::Selected cs(link, hal::ChipSelect::Io);

    if (auto r = link.transfer(ack.with_opcode(UioOp::SectorRd)); !r) {
        return std::unexpected(r.error());
    }
    if (FileSize::of(serve) < FileSize{offset}.advance(nbytes)) {
        return std::unexpected(slot.refusal(Errc::io, ERR_SITE()));
    }
    if (auto r = link.block_write(
            infra::affine::first(infra::affine::from(serve, FileSize{offset}), nbytes)
        );
        !r) {
        return std::unexpected(r.error());
    }

    if (count_blocks)
        diag_.blocks_served.add(blks.tally());
    return {};
}

Ex<bool> BlockSlots::answer_read(
    hal::ISpiTransport& link,
    SlotIndex slot,
    Lba lba,
    std::uint32_t nbytes,
    SectorAck ack
) {
    if (!slot.below<kBlockSlots>() || nbytes == 0)
        return false;

    if (slot_busy(slot))
        return false;
    const std::optional<IStorageChannel::HomeWindow> home = chan_ ? chan_->window(slot)
                                                                  : std::nullopt;
    if (!home)
        return false;
    const BlockSize block_size = home->window.block_size;
    const BlockCount blks = block_size.blocks_in(FileSize{nbytes});

    if (block_size.bytes_of(blks) != FileSize{nbytes})
        return false;
    const ResidentWindow::Hit hit = home->window.hit(
        ResidentWindow::Ask{infra::affine::Run<Lba>{lba, blks}, std::nullopt},
        home->bytes
    );
    if (hit.is != ResidentWindow::Hit::Is::Image)
        return false;
    if (auto r = emit_read_data_phase_(link, slot, hit.bytes, 0, FileSize{nbytes}, ack, blks, true);
        !r) {
        return std::unexpected(r.error());
    }
    return true;
}

Ex<BlockSlots::Pass> BlockSlots::serve_read(
    hal::ISpiTransport& link,
    const SdRequest& req,
    BlockSize block_size,
    SectorAck ack,
    const BlockBacking& backing,
    WindowPolicy policy
) {
    const SlotIndex slot = req.slot;
    const BlockCount blks = req.block_count;
    const ResidentWindow::Ask ask{infra::affine::Run<Lba>{req.lba, blks}, block_size};

    const ReadPass pass{
        link,
        slot,
        req.lba,
        blks,
        block_size,
        block_size.bytes_of(blks),
        ack,
        backing,
        policy
    };

    const std::optional<IStorageChannel::HomeWindow> home = chan_ ? chan_->window(slot)
                                                                  : std::nullopt;
    const ResidentWindow::Hit hit = home ? home->window.hit(ask, home->bytes)
                                         : ResidentWindow::Hit{};

    if (hit.is == ResidentWindow::Hit::Is::Image)
        return answer_read_image_(pass, hit);
    if (hit.is == ResidentWindow::Hit::Is::Substitute) {
        chan_->install(slot, ResidentWindow{});
        return answer_read_substitute_(pass, false);
    }

    const Slot& s = records_[slot].slot;
    const bool no_extent = s.size_bytes.empty()
        && !s.deferred_create
        && policy != WindowPolicy::Extentless;
    if (s.state != Slot::State::Mounted || no_extent || !chan_ || !source_of_(backing)) {
        return answer_read_substitute_(pass, false);
    }
    if (submit_fetch(slot, req.lba, block_size, true, backing, policy)) {

        diag_.deferred_passes.add();
        return Pass::Deferred;
    }
    return answer_read_substitute_(pass, false);
}

Ex<BlockSlots::Pass> BlockSlots::answer_read_changing_(
    const ReadPass& p,
    os::RawMonotonicClock::time_point now
) {
    SlotRecord& r = records_[p.slot];
    if (!clock_.has_value()) {
        diag_.deferred_passes.add();
        return Pass::Deferred;
    }
    if (!r.change_due.has_value() || now < r.change_due->at()) {
        if (!r.change_due.has_value())
            r.change_due = due_after(now, kAnswerDeadlineNs);
        diag_.deferred_passes.add();
        return Pass::Deferred;
    }

    r.change_due = due_after(now, kAnswerDeadlineNs);
    return answer_read_substitute_(p, false);
}

Ex<BlockSlots::Pass> BlockSlots::answer_read_image_(
    const ReadPass& p,
    const ResidentWindow::Hit& image
) {

    const bool blank = records_[p.slot].slot.deferred_create;
    if (auto r = emit_read_data_phase_(
            p.link,
            p.slot,
            image.bytes,
            0,
            p.nbytes,
            p.ack,
            p.blks,
            !blank
        );
        !r) {
        return std::unexpected(r.error());
    }
    if (blank) {
        diag_.blank_filled.add();
        chan_->install(p.slot, ResidentWindow{});
        return Pass::Answered;
    }
    if (image.read_ahead)
        (void)submit_fetch(p.slot, *image.read_ahead, p.block_size, false, p.backing, p.policy);
    return Pass::Answered;
}

Ex<BlockSlots::Pass> BlockSlots::answer_read_overdue_(
    const ReadPass& p,
    os::RawMonotonicClock::time_point now
) {
    SlotRecord::Credit& c = records_[p.slot].data;
    const bool rearmed = c.phase == SlotRecord::Credit::Phase::Rearmed;
    c.phase = SlotRecord::Credit::Phase::Rearmed;
    c.due = due_after(now, bound_of(StorageRequest::Kind::Fetch));
    return answer_read_substitute_(p, rearmed);
}

Ex<BlockSlots::Pass> BlockSlots::answer_read_substitute_(const ReadPass& p, bool rearmed) {
    (rearmed ? diag_.rearmed_substitutes : diag_.blank_filled).add();
    if (auto r = emit_read_data_phase_(
            p.link,
            p.slot,
            substitute_(p.slot, p.lba, p.backing),
            0,
            p.nbytes,
            p.ack,
            p.blks,
            false
        );
        !r) {
        return std::unexpected(r.error());
    }
    return Pass::Answered;
}

Ex<std::span<std::uint8_t>> BlockSlots::drain_write_(
    hal::ISpiTransport& link,
    SlotIndex slot,
    infra::ByteCount payload,
    SectorAck ack
) {

    if (!chan_) {
        return std::unexpected(slot.refusal(Errc::io, ERR_SITE()));
    }

    const std::span<std::uint8_t> drain = chan_->claim(slot);

    if (!payload.fits_in(drain)) {
        return std::unexpected(slot.refusal(Errc::io, ERR_SITE()));
    }
    const std::span<std::uint8_t> part = payload.first_in(drain);

    std::memset(part.data(), 0, part.size());
    hal::Selected cs(link, hal::ChipSelect::Io);

    if (auto r = link.transfer(ack.with_opcode(UioOp::SectorWr)); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = link.block_read(part); !r) {
        return std::unexpected(r.error());
    }
    return part;
}

Ex<BlockSlots::Pass> BlockSlots::serve_write(
    hal::ISpiTransport& link,
    const SdRequest& req,
    BlockSize block_size,
    SectorAck ack,
    const BlockBacking& backing,
    WindowPolicy policy
) {
    if (auto drained = drain_write_(link, req.slot, block_size.window_count(req.block_count), ack);
        !drained) {
        return std::unexpected(drained.error());
    }

    Slot& s = records_[req.slot].slot;
    const infra::OptRef<IImageSource> src = source_of_(backing);
    if (!src || s.state != Slot::State::Mounted) {
        diag_.write_failures.add();
        return Pass::Answered;
    }

    if (policy == WindowPolicy::Extentless) {
        const SaveSlotRule::Write whole{
            .offset = block_size.position_of(req.lba),
            .len = block_size.window_bytes(req.block_count)
        };
        if (whole.len == 0 || !submit_write(req.slot, whole, backing))
            diag_.write_failures.add();
        return Pass::Answered;
    }

    const SaveSlotRule rule{
        .size = s.size_bytes,
        .growable = s.growable,
        .deferred_create = s.deferred_create
    };
    const SaveSlotRule::Plan plan = rule.plan_write(req.lba, block_size, req.block_count);
    switch (plan.act()) {
        case SaveSlotRule::Act::Discard:
            diag_.discarded_writes.add();
            return Pass::Answered;
        case SaveSlotRule::Act::Create: {

            const auto* c = std::get_if<SaveSlotRule::Create>(&plan.arm);
            if (c == nullptr || !submit_create(req.slot, c->len, backing))
                diag_.write_failures.add();
            return Pass::Answered;
        }
        case SaveSlotRule::Act::Write: {
            const auto* w = std::get_if<SaveSlotRule::Write>(&plan.arm);
            if (w == nullptr || !submit_write(req.slot, *w, backing))
                diag_.write_failures.add();
            return Pass::Answered;
        }
        case SaveSlotRule::Act::kCount:
            break;
    }
    return Pass::Answered;
}

Ex<BlockSlots::Pass> BlockSlots::serve_track_read_(
    hal::ISpiTransport& link,
    const SdRequest& req,
    const TrackShape::Ask& ask,
    SectorAck ack,
    const BlockBacking& backing
) {
    const SlotIndex slot = req.slot;
    const TrackShape& shape = records_[slot].slot.track;
    const ReadPass pass{
        link,
        slot,
        req.lba,
        ask.units,
        shape.unit,
        shape.payload_bytes(ask),
        ack,
        backing,
        WindowPolicy::Image
    };
    const std::optional<IStorageChannel::HomeWindow> home = chan_ ? chan_->window(slot)
                                                                  : std::nullopt;
    const ResidentWindow::Hit hit = home ? home->window.track_hit(ask, home->bytes)
                                         : ResidentWindow::Hit{};
    if (hit.is == ResidentWindow::Hit::Is::Image) {
        if (auto r = emit_read_data_phase_(
                link,
                slot,
                hit.bytes,
                0,
                FileSize::of(hit.bytes),
                ack,
                ask.units,
                true
            );
            !r) {
            return std::unexpected(r.error());
        }
        chan_->install(slot, ResidentWindow{});
        return Pass::Answered;
    }
    if (hit.is == ResidentWindow::Hit::Is::Substitute) {
        chan_->install(slot, ResidentWindow{});
        return answer_read_substitute_(pass, false);
    }
    if (submit_track_fetch_(slot, ask, backing)) {

        diag_.deferred_passes.add();
        return Pass::Deferred;
    }
    return answer_read_substitute_(pass, false);
}

Ex<BlockSlots::Pass> BlockSlots::serve_track_write_(
    hal::ISpiTransport& link,
    const SdRequest& req,
    const TrackShape::Ask& ask,
    SectorAck ack,
    const BlockBacking& backing
) {
    const SlotIndex slot = req.slot;
    const Slot& s = records_[slot].slot;
    if (auto drained = drain_write_(link, slot, s.track.unit.window_count(ask.units), ack);
        !drained) {
        return std::unexpected(drained.error());
    }

    if (!source_of_(backing)
        || s.state != Slot::State::Mounted
        || !submit_track_write_(slot, ask, backing)) {
        diag_.write_failures.add();
    }
    return Pass::Answered;
}

Ex<BlockSlots::Pass> BlockSlots::serve(
    hal::ISpiTransport& link,
    const SpiBlockPoll::Decode& d,
    IBlockRoles& roles
) {

    const os::RawMonotonicClock::time_point now = now_at_();
    const Gate gate = gate_(d.req.slot, now);
    if (gate == Gate::Defer || (gate == Gate::Substitute && d.req.write)) {

        diag_.deferred_passes.add();
        return Pass::Deferred;
    }

    const BlockBacking backing = backing_(roles, d.req.slot);

    const TrackShape& shape = records_[d.req.slot].slot.track;
    const std::optional<TrackShape::Ask> track = shape.ask(d.req.lba, d.req.block_count);

    const bool changing = records_[d.req.slot].slot.state == Slot::State::Changing;
    if (gate == Gate::Substitute || (changing && !d.req.write)) {
        const ReadPass pass{
            link,
            d.req.slot,
            d.req.lba,
            d.req.block_count,
            d.block_size,
            track ? shape.payload_bytes(*track) : d.block_size.bytes_of(d.req.block_count),
            d.ack,
            backing,
            d.policy
        };
        auto r = gate == Gate::Substitute ? answer_read_overdue_(pass, now)
                                          : answer_read_changing_(pass, now);
        if (r && *r == Pass::Answered && !track)
            note_read_(d.req, d.block_size);
        return r;
    }
    if (track) {
        return d.req.write ? serve_track_write_(link, d.req, *track, d.ack, backing)
                           : serve_track_read_(link, d.req, *track, d.ack, backing);
    }
    if (d.req.write)
        return serve_write(link, d.req, d.block_size, d.ack, backing, d.policy);
    auto r = serve_read(link, d.req, d.block_size, d.ack, backing, d.policy);
    if (r && *r == Pass::Answered)
        note_read_(d.req, d.block_size);
    return r;
}

void BlockSlots::note_read_(const SdRequest& req, BlockSize block_size) noexcept {
    const infra::affine::Run<Lba> read{req.lba, req.block_count};
    const FileSize end = block_size.image_bytes(read.end());
    FileSize& run = records_[req.slot].slot.read_run;
    if (block_size.image_bytes(read.start) <= run && end > run)
        run = end;
}

Ex<SpiBlockPoll::Decode> BlockSlots::poll_block(
    hal::ISpiTransport& link,
    IBlockRoles& roles,
    std::optional<SdStatusWord> known
) {
    return block_poll_.poll(link, roles, server_, known);
}

void BlockSlots::reset_all() noexcept {
    const os::RawMonotonicClock::time_point now = now_at_();
    for (SlotRecord& r : records_) {
        r.slot = Slot{};
        r.data.phase = SlotRecord::Credit::Phase::Rearmed;
        r.data.due = due_after(now, bound_of(StorageRequest::Kind::Fetch));
        r.ctl.phase = SlotRecord::Credit::Phase::Rearmed;
        r.ctl.due = due_after(now, bound_of(StorageRequest::Kind::Fetch));
    }
    for (SlotServer& sv : server_)
        sv = SlotServer::Session;
    invalidate_all();
}

}
