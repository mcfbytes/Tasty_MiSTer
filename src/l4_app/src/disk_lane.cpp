// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/disk_lane.h"

#include <algorithm>
#include <utility>

#include "hal/ocram_record.h"
#include "hal/reg_word.h"
#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/narrow_duration.h"
#include "infra/run.h"
#include "proto/link/block_slots.h"
#include "proto/sd_stat.h"
#include "svc/blank_save.h"
#include "svc/storage_backend.h"

namespace mister::app {

namespace ocram = hal::ocram;
using State = proto::SlotDoor::State;
using Use = proto::SlotFloors::Use;
using proto::WindowPolicy;

static_assert(
    DiskLane::kLateFiller == proto::link::BlockSlots::kAnswerDeadlineNs,
    "a late file costs a core the same on both carriers"
);

namespace {

[[nodiscard]] ocram::Words written_words(proto::SdStatusWord word) noexcept {
    return ocram::Words::carrying_bytes(
        proto::StagedRequest::of(word.block_size(), word.block_count()).bytes()
    );
}

[[nodiscard]] SaveSlotBlocks::Facts facts_of(const proto::SlotDoor& door) noexcept {
    const proto::SlotAttributes& attr = door.attr;
    return {
        .writable = attr.writable,
        .growable = attr.growable,
        .deferred_create = attr.deferred_create,
        .channel_size = attr.channel_bytes != proto::FileSize{} ? attr.channel_bytes
                                                                : door.announced,
        .run = door.run
    };
}

[[nodiscard]] bool serves(
    const svc::ISaveFilesOnIo::Save& save,
    const proto::SlotDoor& door
) noexcept {
    return save.file && door.attach != proto::StorageSeq::kRefused && save.attach == door.attach;
}

[[nodiscard]] constexpr ocram::Words ring_words(ocram::Words answer) noexcept {
    ocram::Words out = answer + ocram::Words{1};
    for (ocram::Words at = DiskLane::kFirstSegment; at < answer; at += DiskLane::kSegment)
        out += ocram::Words{1};
    return out;
}

}

DiskLane::DiskLane(Wiring w) noexcept : Base(w.grant, w.lease, w.route), w_(std::move(w)) {
    w_.pump.take_disk(*this);
}

infra::ByteCount DiskLane::Transfer::bytes() const noexcept {
    if (!track)
        return ask.bytes();
    return door.attr.track.unit.window_count(track->units);
}

void DiskLane::serve(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept {
    TASTY_SEAT_BODY(DiskLane);
    pass_(saves);
    if (leaving_ && !holds_ring())
        leave_();
}

void DiskLane::pass_(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept {
    w_.floors.look();
    note_hold_();
    no_room_ = false;
    write_ended_ = false;
    if (phase_ == Phase::Storing)
        return store_(saves);
    if (!Base::take_pass_() || !lease_() || !stands_())
        return;

    const bool read = w_.pump.drain(nonce_, {.rang = w_.pump.rang()});
    if (!progress_(read))
        return;
    if (phase_ == Phase::Reading)
        send_();
    release_();
    if (phase_ == Phase::Storing)
        return store_(saves);
    if (leaving_)
        return;
    if (asked_ && phase_ == Phase::Idle) {

        if (!(write_ended_ && asked_->word.writes()))
            answer_(saves);
        return;
    }
    if (ahead_ && saves && (phase_ == Phase::Idle || phase_ == Phase::Settling))
        read_ahead_(*saves);
}

bool DiskLane::idle() const noexcept {
    TASTY_SEAT_BODY(DiskLane);
    return Base::idle() && phase_ != Phase::Storing;
}

bool DiskLane::quiescent() const noexcept {
    TASTY_SEAT_BODY(DiskLane);
    return may_stop() && !leaving_;
}

bool DiskLane::may_stop() const noexcept {
    TASTY_SEAT_BODY(DiskLane);
    return phase_ != Phase::Storing && !holds_ring();
}

bool DiskLane::holds_ring() const noexcept {
    TASTY_SEAT_BODY(DiskLane);
    if (phase_ != Phase::Writing)
        return false;
    return !behind_since_ || w_.clock.now() - *behind_since_ < kNoProgress;
}

infra::ParkTimeout DiskLane::poll_period() const noexcept {
    TASTY_SEAT_BODY(DiskLane);
    return Base::bound() && (phase_ != Phase::Idle || no_room_) ? kOpenPoll : infra::kForever;
}

void DiskLane::on_pause() noexcept {
    TASTY_SEAT_BODY(DiskLane);
    leaving_ = holds_ring();
    if (!leaving_)
        leave_();
}

void DiskLane::leave_() noexcept {
    leaving_ = false;
    Base::on_pause();
    w_.pump.let_go();
}

void DiskLane::on_resume() noexcept {
    TASTY_SEAT_BODY(DiskLane);
    if (!leaving_)
        return Base::on_resume();
    leaving_ = false;
}

void DiskLane::on_stop() noexcept {
    TASTY_SEAT_BODY(DiskLane);
    Base::on_stop();
    w_.floors.leave();
}

bool DiskLane::accepts_hook_(const DiskLaneGrant& g) const noexcept {
    return g.live();
}

void DiskLane::prepare_hook_(const DiskLaneGrant& g) noexcept {
    writer_.emplace(Writer::redeem(g.body.ring));
    if (g.body.ring.nonce() == nonce_)
        return;
    nonce_ = g.body.ring.nonce();
    asked_.reset();
    last_.reset();
}

bool DiskLane::arm_hook_(const DiskLaneGrant& g) noexcept {
    return w_.pump.adopt(nonce_) && w_.pump.open_line(nonce_) && w_.floors.enter(g.gen);
}

void DiskLane::bind_hook_(const DiskLaneGrant&) noexcept {
    w_.pump.enable_line(nonce_, true);
    tail_seen_ = writer_->tail();
    touch_();
}

void DiskLane::answer_hook_(proto::BuildGeneration gen) noexcept {
    tally_.bind_gen = gen;
    publish_();
}

void DiskLane::unbind_hook_() noexcept {
    w_.pump.enable_line(nonce_, false);
    pages_.drop_all();
    ahead_.reset();
    switch (phase_) {
        case Phase::Idle:
        case Phase::Storing:
            break;
        case Phase::Settling:
            finish_();
            break;
        case Phase::Reading:
            put_back_();
            break;
        case Phase::Writing:
            tally_.cut.add();
            tally_.gone = grant_.gen;
            phase_ = Phase::Idle;
            w_.floors.leave();
            break;
    }
    writer_.reset();
}

void DiskLane::lose_() noexcept {
    phase_ = Phase::Idle;
    tally_.gone = grant_.gen;
    w_.floors.leave();
    release_();
    unbind_();
}

bool DiskLane::stands_() noexcept {
    if (writer_ && writer_->echoed() && !writer_->faulted() && writer_->bound())
        return true;
    (work_open_() ? tally_.lost : tally_.left_idle).add();
    lose_();
    return false;
}

bool DiskLane::work_open_() const noexcept {
    return phase_ != Phase::Idle || asked_.has_value();
}

bool DiskLane::idle_bound_hook_() const noexcept {
    if (asked_)
        return no_room_;
    return !(ahead_ && (phase_ == Phase::Idle || phase_ == Phase::Settling));
}

EvtTake DiskLane::take_record(const EvtRecord& rec, const EvtReader& ring) noexcept {
    TASTY_SEAT_BODY(DiskLane);

    if (!Base::bound())
        return EvtTake::Later;
    const std::optional<ocram::DiskArg> arg = rec.header ? rec.header->disk_arg()
                                                         : std::optional<ocram::DiskArg>{};
    if (!arg)
        return EvtTake::Stray;
    if (rec.header->kind() == ocram::RecordHeader::Kind::Dreq)
        return take_request_(arg->tag(), rec, ring);
    take_segment_(*arg, rec, ring);
    return EvtTake::Taken;
}

EvtTake DiskLane::take_request_(
    ocram::LaneTag tag,
    const EvtRecord& rec,
    const EvtReader& ring
) noexcept {
    if (rec.header->len() != ocram::RecordHeader::kDreqWords)
        return EvtTake::Stray;
    if (last_ == tag || (asked_ && asked_->tag == tag)) {
        tally_.repeats.add();
        return EvtTake::Taken;
    }
    std::array<std::uint32_t, ocram::RecordHeader::kDreqWords.size()> words{};
    (void)ring.read_payload(rec, words);
    asked_ = Asked{
        .tag = tag,
        .word = proto::SdStatusWord::of(hal::RegWord{words[0]}),
        .lba = proto::Lba::of(hal::RegWord{words[1]}),
        .at = w_.clock.now()
    };
    last_.reset();
    tally_.requests.add();
    return EvtTake::Taken;
}

void DiskLane::take_segment_(
    ocram::DiskArg arg,
    const EvtRecord& rec,
    const EvtReader& ring
) noexcept {
    const ocram::Words len = rec.header->len();
    if (phase_ != Phase::Writing || arg.tag() != cur_.asked.tag) {
        if (len != ocram::Words{})
            tally_.strays.add();
        return;
    }
    touch_();
    cur_.begun = true;
    if (cur_.wrong || kSegment < len || cur_.total - cur_.moved < len) {
        cur_.wrong = true;
    } else {
        const std::span<const std::uint32_t> got = ring.read_payload(rec, words_);
        infra::store_le_run(got, cur_.moved.bytes().past_in(pages_.current()));
        cur_.moved += len;
    }
    if (!arg.last())
        return;
    due_.reset();
    if (cur_.wrong || cur_.moved != cur_.total) {
        tally_.wrong_total.add();
        phase_ = Phase::Settling;
        return;
    }
    tally_.writes.add();
    phase_ = Phase::Storing;
}

bool DiskLane::progress_(bool read) noexcept {
    const TimePoint now = w_.clock.now();
    if (const ocram::RingIndex tail = writer_->tail(); tail != tail_seen_) {
        tail_seen_ = tail;
        touched_ = now;
    }

    const bool behind = !read || w_.pump.blocked();
    if (!behind) {
        behind_since_.reset();
    } else {
        touched_ = now;
        if (!behind_since_)
            behind_since_ = now;
    }
    switch (phase_) {
        case Phase::Idle:
        case Phase::Storing:
            return true;
        case Phase::Reading:
        case Phase::Writing:
            if (asked_) {
                withdraw_();
                return true;
            }
            if (phase_ == Phase::Writing && !cur_.begun && writer_->drained()) {
                if (behind || !due_) {
                    due_ = os::Deadline::at_point(now + kNoSegment);
                } else if (due_->expired_at(now)) {
                    withdraw_();
                    return true;
                }
            }
            break;
        case Phase::Settling:
            if (asked_ || (due_ && due_->expired_at(now))) {
                finish_();
                return true;
            }
            if (!due_ && writer_->drained())
                due_ = os::Deadline::at_point(now + kCoreEnds);
            break;
    }
    if (now - touched_ < kNoProgress)
        return true;
    tally_.stuck.add();
    lose_();
    return false;
}

void DiskLane::withdraw_() noexcept {
    tally_.withdrawn.add();
    close_();
}

void DiskLane::put_back_() noexcept {
    if (!asked_)
        asked_ = cur_.asked;
    last_.reset();
    close_();
}

void DiskLane::finish_() noexcept {
    if (cur_.dir == proto::BlockDir::Read && !cur_.track) {
        w_.floors.note_read(
            cur_.slot(),
            cur_.door.run,
            cur_.ask.block_size,
            infra::affine::Run<proto::Lba>{cur_.asked.lba, cur_.ask.count}
        );
    }
    close_();
}

void DiskLane::close_() noexcept {
    w_.floors.end(cur_.slot());
    write_ended_ = write_ended_ || cur_.dir == proto::BlockDir::Write;
    phase_ = Phase::Idle;
    due_.reset();
}

DiskLane::Answer DiskLane::answer_for_(
    const proto::SlotDoor& door,
    WindowPolicy policy,
    proto::BlockDir dir,
    bool ours
) noexcept {
    if (door.state == State::Empty || door.state == State::Held)
        return Answer::Skip;
    const bool live = policy == WindowPolicy::Live;
    if (ours && (live || door.state == State::Open))
        return Answer::Serve;

    if (door.state == State::Open || (live && door.attach != proto::StorageSeq::kRefused))
        return dir == proto::BlockDir::Write ? Answer::Skip : Answer::Late;
    if (dir == proto::BlockDir::Write)
        return Answer::Drop;
    return door.state == State::Vacant ? Answer::Filler : Answer::Late;
}

DiskLane::Answer DiskLane::late_answer_(proto::SlotIndex slot, proto::DoorGen gen) noexcept {
    LateWait& wait = late_[slot];
    const TimePoint now = w_.clock.now();
    const bool armed = wait.gen == gen && wait.due;
    if (armed && !wait.due->expired_at(now))
        return Answer::Skip;
    wait = LateWait{.gen = gen, .due = os::Deadline::at_point(now + kLateFiller)};
    return armed ? Answer::Late : Answer::Skip;
}

void DiskLane::answer_(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept {
    const Asked ask = *asked_;
    if (!saves)
        return skip_();
    if (!ask.word.valid() || !ask.word.decoded()) {
        skip_();
        if (!no_room_)
            tally_.bad.add();
        return;
    }
    const proto::SlotIndex slot = ask.word.slot();
    const proto::SlotDoor door = w_.floors.door(slot);
    const proto::BlockGeometry geo = door.rule.at(slot, ask.lba, ask.word.block_size());
    const proto::StagedRequest staged = proto::StagedRequest::of(
        geo.block_size,
        ask.word.block_count()
    );
    const proto::BlockDir dir = proto::SdStat::of(ask.word).dir();
    const Save save = saves->save_on_io(slot);
    Answer how = answer_for_(door, geo.policy, dir, serves(save, door));
    if (how == Answer::Late)
        how = late_answer_(slot, door.gen);
    if (how == Answer::Skip)
        return skip_();
    if (how == Answer::Serve)
        late_[slot] = LateWait{};
    cur_ = Transfer{
        .asked = ask,
        .door = door,
        .ask = staged,
        .policy = geo.policy,
        .track = door.attr.track.ask(ask.lba, staged.count),
        .dir = dir,
        .drop = how == Answer::Drop
    };
    if (dir == proto::BlockDir::Write)
        return open_write_();
    open_read_(*saves, save, how);
}

void DiskLane::skip_() noexcept {
    if (!lease_())
        return;
    if (writer_->publish(ocram::RecordHeader::dskip(asked_->tag), {})) {
        tally_.skips.add();
        last_ = asked_->tag;
        asked_.reset();
    } else {
        no_room_ = true;
    }
    release_();
}

void DiskLane::begin_(Phase phase, Use use) noexcept {
    last_ = cur_.asked.tag;
    asked_.reset();
    due_.reset();
    behind_since_.reset();
    phase_ = phase;
    w_.floors.begin(cur_.slot(), use);
    touch_();
}

void DiskLane::open_read_(const svc::ISaveFilesOnIo& saves, const Save& save, Answer how) noexcept {
    begin_(Phase::Reading, Use::Read);
    if (how == Answer::Serve) {
        fill_(saves, save);
    } else {
        (how == Answer::Late ? tally_.late_filler : tally_.filler).add();
        if (cur_.door.attr.deferred_create) {
            const std::span<std::byte> page = pages_.claim();
            svc::fill_absent(save.blank, cur_.asked.lba, infra::byte_cast<std::uint8_t>(page));
            cur_.out = pages_.head(cur_.bytes());
        }
    }

    const infra::ByteCount bytes = cur_.out.empty() ? cur_.bytes() : cur_.out.len;
    cur_.total = std::max(ocram::Words{1}, ocram::Words::carrying_bytes(bytes));
    if (!lease_() || !stands_())
        return;

    (void)w_.pump.drain(nonce_, {.rang = w_.pump.rang()});
    touch_();
    if (asked_) {
        withdraw_();
    } else {
        send_();
    }
    release_();
}

void DiskLane::fill_(const svc::ISaveFilesOnIo& saves, const Save& save) noexcept {
    svc::IStorageBackend& file = *save.file;
    file.note_tag(cur_.door.tag);
    if (!cur_.track && cur_.policy == WindowPolicy::Image)
        return fill_image_(saves);
    const std::span<std::byte> page = pages_.claim();
    if (cur_.track) {
        svc::ITrackBackend* const tracks = file.track_capability();
        if (tracks != nullptr) {
            if (const Ex<infra::ByteCount> n = tracks->read_track(*cur_.track, page))
                cur_.out = pages_.head(*n);
        }
    } else if (
        const Ex<infra::ByteCount> n = file.read_at(
            cur_.ask.block_size.position_of(cur_.asked.lba),
            page
        )
    ) {

        n->zero_past_in(page);
        if (!n->empty())
            cur_.out = pages_.head(cur_.bytes());
    }
    if (cur_.out.empty())
        tally_.filler.add();
}

void DiskLane::fill_image_(const svc::ISaveFilesOnIo& saves) noexcept {
    const proto::SlotIndex slot = cur_.slot();
    const proto::BlockSize size = cur_.ask.block_size;
    const DiskPages::Key key = DiskPages::Key::of(slot, cur_.door);
    const proto::ResidentWindow::Ask ask{{cur_.asked.lba, cur_.ask.count}, size};
    std::optional<DiskPages::Found> found = pages_.find(key, ask);
    if (!found) {
        const std::span<std::byte> page = pages_.claim();
        const SaveSlotBlocks::Read
            read = blocks_.read(saves, slot, facts_of(cur_.door), size, cur_.asked.lba, page);
        cur_.out = pages_.head(cur_.bytes());
        if (read == SaveSlotBlocks::Read::Blank)
            return tally_.filler.add();
        pages_.keep(key, cur_.asked.lba, size, false);
        found = pages_.find(key, ask);
        if (!found)
            return;
    }
    cur_.out = found->part;
    if (found->ahead)
        tally_.ahead_hit.add();
    if (found->next)
        ahead_ = Ahead{.key = key, .base = *found->next, .size = size};
}

void DiskLane::send_() noexcept {
    w_.floors.look();
    const proto::SlotIndex slot = cur_.slot();
    if (DiskPages::Key::of(slot, w_.floors.door(slot)) != DiskPages::Key::of(slot, cur_.door))
        return put_back_();
    if (writer_->room() < ring_words(cur_.total))
        return;
    while (cur_.moved < cur_.total) {
        const ocram::Words n = std::min(
            cur_.begun ? kSegment : kFirstSegment,
            cur_.total - cur_.moved
        );
        ocram::DiskArg arg = ocram::DiskArg::of(cur_.asked.tag);
        if (cur_.moved + n == cur_.total)
            arg = arg.as_last();
        const std::optional<ocram::RecordHeader> header = ocram::RecordHeader::dseg(arg, n);
        if (!header || !writer_->publish(*header, pack_(n)))
            return;
        if (!cur_.begun)
            note_wait_();
        cur_.begun = true;
        cur_.moved += n;
        touch_();
    }
    tally_.reads.add();
    due_.reset();
    phase_ = Phase::Settling;
}

std::span<const std::uint32_t> DiskLane::pack_(ocram::Words n) noexcept {
    const std::span<std::uint32_t> out = n.prefix_of(std::span<std::uint32_t>{words_});
    const std::span<const std::byte> from = cur_.moved.bytes().past_in(pages_.bytes_of(cur_.out));
    const std::size_t whole = std::min(out.size(), from.size() / ocram::Words::kWordBytes);
    infra::load_le_run(from, out.first(whole));
    std::span<std::uint32_t> rest = out.subspan(whole);
    std::ranges::fill(rest, 0u);
    const std::span<const std::byte> odd = from.subspan(whole * ocram::Words::kWordBytes);
    if (!rest.empty() && !odd.empty()) {
        std::array<std::byte, ocram::Words::kWordBytes> word{};
        std::ranges::copy(odd, word.begin());
        rest.front() = infra::load_le<std::uint32_t>(std::span{word});
    }
    return out;
}

void DiskLane::open_write_() noexcept {
    if (!lease_())
        return;
    if (writer_->room() < ocram::Words{1}) {
        no_room_ = true;
        release_();
        return;
    }
    pages_.drop(cur_.slot());
    if (ahead_ && ahead_->key.slot == cur_.slot())
        ahead_.reset();

    std::ranges::fill(pages_.claim(), std::byte{});
    cur_.total = written_words(cur_.asked.word);
    begin_(Phase::Writing, Use::Write);
    if (!writer_->publish(ocram::RecordHeader::dtake(cur_.asked.tag), {})) {
        withdraw_();
    }
    note_wait_();
    release_();
}

void DiskLane::store_(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept {
    const Save save = saves ? saves->save_on_io(cur_.slot()) : Save{};
    if (cur_.drop) {
        tally_.dropped.add();
    } else if (!serves(save, cur_.door)) {
        tally_.write_fails.add();
    } else {
        store_in_(*saves, *save.file);
    }
    touch_();
    phase_ = Phase::Settling;
    due_ = os::Deadline::at_point(touched_ + kCoreEnds);
    if (!Base::bound())
        close_();
    publish_();
}

void DiskLane::store_in_(const svc::ISaveFilesOnIo& saves, svc::IStorageBackend& file) noexcept {
    const std::span<const std::byte> data = cur_.bytes().first_in(
        std::span<const std::byte>{pages_.current()}
    );
    file.note_tag(cur_.door.tag);
    if (cur_.track) {
        svc::ITrackBackend* const tracks = file.track_capability();
        if (tracks == nullptr || !tracks->write_track(*cur_.track, data))
            tally_.write_fails.add();
        return;
    }
    const proto::BlockSize size = cur_.ask.block_size;
    if (cur_.policy != WindowPolicy::Image) {
        const Ex<infra::ByteCount> n = file.write_at(size.position_of(cur_.asked.lba), data);
        if (!n || !n->covers(data))
            tally_.write_fails.add();
        return;
    }

    switch (blocks_.write(saves, cur_.slot(), facts_of(cur_.door), size, cur_.asked.lba, data)) {
        case SaveSlotBlocks::Write::Wrote:
            break;
        case SaveSlotBlocks::Write::Created:
            tally_.creates.add();
            break;
        case SaveSlotBlocks::Write::Discarded:
            tally_.discards.add();
            break;
        case SaveSlotBlocks::Write::Failed:
        case SaveSlotBlocks::Write::NoFile:
            tally_.write_fails.add();
            break;
    }
}

void DiskLane::read_ahead_(const svc::ISaveFilesOnIo& saves) noexcept {
    const Ahead a = *ahead_;
    ahead_.reset();
    const proto::SlotDoor& door = w_.floors.door(a.key.slot);
    if (door.state != State::Open || DiskPages::Key::of(a.key.slot, door) != a.key)
        return;
    const Save save = saves.save_on_io(a.key.slot);
    if (!serves(save, door) || pages_.holds(a.key, a.base, a.size))
        return;
    save.file->note_tag(door.tag);
    const std::span<std::byte> page = pages_.claim();
    if (blocks_.read(saves, a.key.slot, facts_of(door), a.size, a.base, page)
        == SaveSlotBlocks::Read::Blank) {
        return;
    }
    pages_.keep(a.key, a.base, a.size, true);
    tally_.ahead_made.add();
    publish_();
}

void DiskLane::note_wait_() noexcept {
    tally_.wait_max = infra::worst(tally_.wait_max, w_.clock.now() - cur_.asked.at);
}

void DiskLane::note_hold_() noexcept {
    const bool owed = w_.floors.answer_owed();
    if (owed == held_since_.has_value())
        return;
    const TimePoint now = w_.clock.now();
    if (owed) {
        held_since_ = now;
        return;
    }
    tally_.hold_max = infra::worst(tally_.hold_max, now - *held_since_);
    held_since_.reset();
}

}
