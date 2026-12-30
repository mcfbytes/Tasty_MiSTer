// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/akiko_drive.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "cores/minimig/cd_bridge.h"
#include "cores/minimig/cd_bus.h"
#include "cores/minimig/cd_saves.h"
#include "infra/affine.h"
#include "infra/message_sum.h"
#include "infra/span_cut.h"
#include "svc/disc/subcode_interleaver.h"
#include "svc/msf.h"
#include "svc/read_bounded.h"

namespace mister::cores::minimig {

namespace {

using proto::Lba;
using svc::disc::kRedBookPregap;
using Presence = svc::StorageProbe::Presence;

constexpr infra::ByteOffset kInfoFirmwareAt{2};
constexpr infra::ByteOffset kMultiModeAt{7};
constexpr infra::ByteOffset kMultiRateAt{8};
constexpr std::byte kDoubleSpeed{0x40};
constexpr std::byte kDataRead{0x80};
constexpr std::byte kLedStrobe{0x80};

constexpr infra::ByteOffset kCascadeFrom{25};

Lba msf_frames(std::span<const std::byte, 3> bytes) noexcept {
    constexpr std::size_t kFrameAt = 2;
    return svc::Msf{
        std::to_integer<std::uint8_t>(bytes[0]),
        std::to_integer<std::uint8_t>(bytes[1]),
        std::to_integer<std::uint8_t>(bytes[kFrameAt])
    }
        .lba_of_bcd();
}

bool is_none(const proto::DiskAct& act) noexcept {
    return act.kind() == proto::DiskAct::Kind::None;
}

std::optional<std::vector<std::byte>> read_exact(
    const svc::Vfs& vfs,
    std::string_view path,
    std::size_t bytes
) {
    auto got = svc::read_bounded(vfs, path, bytes + 1);
    if (!got || got->size() != bytes)
        return std::nullopt;
    return std::move(*got);
}

[[nodiscard]] Ex<bool> takes_shared(
    const svc::Vfs& vfs,
    std::string_view own,
    infra::ByteCount bytes
) {
    const auto mine = vfs.probe().presence(own);
    if (!mine)
        return std::unexpected(mine.error());
    if (*mine == Presence::Present)
        return false;
    const SavePath shared = cd32_shared_save_path();
    const auto old = vfs.probe().presence(shared.view());
    if (!old)
        return std::unexpected(old.error());
    if (*old == Presence::Absent)
        return false;
    const auto image = svc::read_bounded(vfs, shared.view(), (bytes + infra::ByteCount{1}).size());
    if (!image)
        return std::unexpected(image.error());
    return infra::ByteCount{image->size()} == bytes;
}

}

void AkikoDrive::halt_() noexcept {
    playing_ = false;
    paused_ = false;
    read_.reset();
    cdda_play_.reset();
    notice_ = akiko::PlayNotice::None;
}

void AkikoDrive::end_scan_() noexcept {
    toc_.disarm();
    toc_last_.reset();
    scan_tail_ = false;
}

void AkikoDrive::guest_reset_() noexcept {
    initialized_ = akiko::Handshake::Fresh;
    halt_();
    led_on_ = false;
    media_push_pending_ = false;
    swap_ = Swap::None;
    end_scan_();
    pickup_.turn_at(SectorRate::kSingle);
    commands_held_to_ = {};
    commands_.clear();
    front_deferred_ = false;
    music_turn_ = false;
    counter_.reset();
    reply_owed_.reset();
    subcode_owed_.reset();
    flush_owed_ = true;
}

void AkikoDrive::reload_after_a_reset_() noexcept {
    if (save_load_ != SaveLoad::Unproven)
        return;
    save_load_ = SaveLoad::Owed;
    reloading_ = true;
}

void AkikoDrive::init() noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    guest_reset_();
    flush_owed_ = false;
    resets_seen_.reset();
    media_ = Media::Unknown;
    media_event_ = false;
    toc_.clear();
    pickup_ = {};
    prefetch_.invalidate();

    reload_after_a_reset_();
}

void AkikoDrive::forget() noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    active_ = false;
    disc_.reset();
    save_path_ = {};
    unsaved_ = false;
    store_to_.reset();
    read_out_.reset();
    read_again_at_ = {};
    verify_due_.reset();
    save_load_ = SaveLoad::Settled;
    leaving_ = false;
    pending_ = Pending::None;
    counts_resets_ = false;
    disc_path_.clear();
    spin_owed_.reset();
    spun_up_at_ = {};
    init();
    tally_ = {};
}

void AkikoDrive::bind(std::optional<CdDisc> disc, std::string_view path) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    media_event_ = true;
    disc_ = std::move(disc);
    if (!disc_)
        path = {};
    if (std::string_view{disc_path_} != path) {
        disc_path_.assign(path);
        spun_up_at_ = {};
        spin_owed_.reset();
        if (disc_)
            spin_owed_ = initialized_ == akiko::Handshake::Identified ? kSpinUpWarm : kSpinUpCold;
    }
    const SavePath next = cd_save_path(CdSave::Cd32Nvram, path);
    if (next == save_path_)
        return;
    if (unsaved_ && save_load_failed())
        tally_.saves_blocked.add();
    reloading_ = false;

    if (!store_to_ && !save_path_.empty())
        store_to_ = save_load_ == SaveLoad::Settled ? save_path_ : SavePath{};

    if (!store_to_)
        unsaved_ = status_.akiko_nvram_dirty();
    save_path_ = next;
    verify_due_.reset();
    save_load_ = save_path_.empty() ? SaveLoad::Settled : SaveLoad::Owed;
}

void AkikoDrive::on_status(CdStatus status) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    status_ = status;
    counter_.reset();
    tally_.status = status.word;
    tally_.passes.add();
    if (status.akiko_nvram_dirty())
        unsaved_ = true;
    else if (read_out_)
        read_out_->seen_down = true;
    const GuestResets resets = status.guest_resets();
    if (resets.counted())
        counts_resets_ = true;
    const bool again = resets_seen_ && *resets_seen_ != resets;
    resets_seen_ = resets;
    if (!again || !active_)
        return;
    tally_.resets.add();
    guest_reset_();
    read_again_at_ = {};

    reload_after_a_reset_();
}

void AkikoDrive::on_command(std::span<const std::byte> bytes) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    if (bytes.empty())
        return;
    if (read_out_)
        read_out_->guest_ran = true;
    if (commands_.full()) {
        tally_.refused.add();
        return;
    }
    Command c{};
    c.len = infra::ByteCount{std::min(bytes.size(), akiko::kFrameMax)};
    std::ranges::copy(infra::affine::first(bytes, c.len), c.bytes.begin());
    commands_.push(c);
}

void AkikoDrive::on_sector_counter(akiko::SectorCounter counter) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    counter_ = counter;
}

void AkikoDrive::on_osd(bool shown) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    if (shown && !osd_was_shown_)
        owe_store_();
    osd_was_shown_ = shown;
}

void AkikoDrive::leaving() noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    if (!active_)
        return;
    leaving_ = true;
    owe_store_();
}

void AkikoDrive::owe_store_() noexcept {
    if (!unsaved_ || store_to_)
        return;

    if (save_load_ == SaveLoad::Settled)
        store_to_ = save_file_();
    else if (save_load_failed())
        tally_.saves_blocked.add();
}

void AkikoDrive::settled(std::span<const std::byte> bulk) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    switch (std::exchange(pending_, Pending::None)) {
        case Pending::NvramDump:
            dumped_(bulk.first(kNvramBytes));
            return;
        case Pending::Flush:
            flush_owed_ = false;
            return;
        case Pending::Reply:
            reply_owed_.reset();
            tally_.replies.add();
            return;
        case Pending::LastSector:
            read_.reset();
            return;
        case Pending::None:
        case Pending::Write:
        case Pending::Audio:
            return;
    }
}

void AkikoDrive::lost() noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    pending_ = Pending::None;
    subcode_owed_.reset();
}

std::span<const Track> AkikoDrive::tracks_() const noexcept {
    return disc_ ? disc_->rows() : std::span<const Track>{};
}

bool AkikoDrive::audio_at_(Lba lba) const noexcept {
    const std::span<const Track> rows = tracks_();
    const std::optional<svc::TrackIndex> in = CdDisc::track_at(rows, lba, CdDisc::Gap::Own);
    if (in)
        return !CdDisc::data(infra::at_index(rows, *in));
    if (const std::optional<svc::TrackIndex> at = CdDisc::track_ahead(rows, lba))
        return !CdDisc::data(infra::at_index(rows, *at));

    const svc::TrackCount real = CdDisc::real_tracks(rows);
    return !real.empty()
        && lba < rows.back().start
        && !CdDisc::data(infra::at_index(rows, real.last_index()));
}

proto::DiskAct AkikoDrive::written_(proto::DiskAct act) noexcept {
    if (!is_none(act))
        pending_ = Pending::Write;
    return act;
}

void AkikoDrive::media_edge_(Instant now) noexcept {
    const Media level = mounted_() ? Media::Present : Media::Absent;
    if (level == media_ && !media_event_)
        return;
    const bool swap = media_event_
        && level == Media::Present
        && initialized_ != akiko::Handshake::Fresh;
    media_event_ = false;
    pickup_.lose();
    prefetch_.invalidate();
    halt_();
    end_scan_();
    toc_.clear();
    flush_owed_ = active_;
    media_ = level;
    media_push_pending_ = true;
    if (swap)
        swap_ = Swap::Removal;
    if (present_())
        toc_.build(tracks_());
    if (present_() && !swap)
        spin_up_(now);
}

void AkikoDrive::spin_up_(Instant now) noexcept {
    if (const std::optional<std::chrono::milliseconds> takes = std::exchange(spin_owed_, {}))
        spun_up_at_ = now + *takes;
}

proto::DiskAct AkikoDrive::owed(BulkBytes bulk) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    if (leaving_)
        return {};
    if (flush_owed_) {
        pending_ = Pending::Flush;
        return cd_bus::write_words(cd_bridge::kCddaFlush, {}, bulk);
    }
    if (subcode_owed_) {
        const akiko::Subcode sub = *std::exchange(subcode_owed_, std::nullopt);
        return cd_bus::write_bytes(cd_bridge::kAkikoSubcode, sub, bulk).ending();
    }

    if (!reply_owed_ || status_.akiko_rx_busy())
        return {};
    pending_ = Pending::Reply;
    return cd_bus::write_bytes(
        cd_bridge::kAkikoCommand,
        infra::affine::first(std::span(reply_owed_->bytes), reply_owed_->len),
        bulk
    );
}

proto::DiskAct AkikoDrive::next(Instant now, BulkBytes bulk) noexcept {
    TASTY_SEAT_BODY(AkikoDrive);
    if (leaving_)
        return active_ ? saves_(now, bulk) : proto::DiskAct::none();
    media_edge_(now);
    if (!active_)
        return {};
    if (proto::DiskAct a = owed(bulk); !is_none(a))
        return a;
    if (proto::DiskAct a = saves_(now, bulk); !is_none(a))
        return a;
    if (scan_tail_ && !status_.akiko_rx_busy()) {
        scan_tail_ = false;
        commands_held_to_ = now + kTurnAround;
    }
    if (proto::DiskAct a = pushes_(now, bulk); !is_none(a))
        return a;
    if (proto::DiskAct a = notices_(now, bulk); !is_none(a))
        return a;

    if (std::exchange(music_turn_, false))
        if (proto::DiskAct a = cdda_(bulk); !is_none(a))
            return a;
    if (proto::DiskAct a = command_(now, bulk); !is_none(a)) {
        music_turn_ = true;
        return a;
    }
    if (proto::DiskAct a = cdda_(bulk); !is_none(a))
        return a;
    return sector_(now, bulk);
}

std::optional<AkikoDrive::Instant> AkikoDrive::deadline(Instant now) const noexcept {
    if (!active_)
        return std::nullopt;
    if (leaving_)
        return store_to_ && !read_out_ ? std::optional{read_again_at_} : std::nullopt;
    std::optional<Instant> at{};
    const auto sooner = [&at](Instant t) {
        at = at ? std::min(*at, t) : t;
    };
    if (swap_ == Swap::Settling && media_push_pending_)
        sooner(arrival_at_);
    if (verify_due_)
        sooner(*verify_due_);
    if (store_to_ && !read_out_)
        sooner(read_again_at_);
    if (initialized_ == akiko::Handshake::Identified && toc_.dripping())
        sooner(spinning_up_(now) ? spun_up_at_ : toc_last_ ? *toc_last_ + kTocPeriod : now);
    if (!commands_.empty())
        sooner(commands_held_to_);
    if (notice_ == akiko::PlayNotice::Starting)
        sooner(notify_at_);
    if (notice_ == akiko::PlayNotice::Settling)
        sooner(now + kPass);
    return at;
}

proto::DiskAct AkikoDrive::saves_(Instant now, BulkBytes bulk) noexcept {

    if (store_to_) {
        const proto::DiskAct read = store_(now);
        if (store_to_)
            return read;
    }
    if (leaving_)
        return {};

    if (save_load_ == SaveLoad::Owed && mounted_()) {
        save_load_ = SaveLoad::Settled;
        if (!save_path_.empty()) {
            const SavePath shared = cd32_shared_save_path();
            const Ex<bool> migrate = takes_shared(
                vfs_,
                save_path_.view(),
                infra::ByteCount{kNvramBytes}
            );
            if (!migrate) {
                load_lost_();
                return {};
            }
            const proto::DiskAct a = load_nvram_(
                *migrate ? shared.view() : save_path_.view(),
                now,
                bulk
            );
            if (!is_none(a))
                return a;
        }
    }
    if (verify_due_ && now >= *verify_due_)
        return dump_(Dump::Verify);
    return {};
}

proto::DiskAct AkikoDrive::pushes_(Instant now, BulkBytes bulk) noexcept {
    if (status_.akiko_rx_busy())
        return {};
    if (initialized_ == akiko::Handshake::Fresh) {
        initialized_ = akiko::Handshake::Greeted;
        media_push_pending_ = false;
        if (present_())
            announce_(true);
    } else if (swap_ == Swap::Removal) {
        announce_(false);
        swap_ = Swap::Settling;
        arrival_at_ = now + kSwapSettle;
    } else if (media_push_pending_ && (swap_ != Swap::Settling || now >= arrival_at_)) {
        swap_ = Swap::None;
        media_push_pending_ = false;
        announce_(present_());
        toc_.build(tracks_());
        if (present_())
            spin_up_(now);
    } else if (
        initialized_ == akiko::Handshake::Identified
        && toc_.dripping()
        && !spinning_up_(now)
        && (!toc_last_ || now - *toc_last_ >= kTocPeriod)
    ) {
        toc_last_ = now;
        if (const std::optional<akiko::SubqReply> e = toc_.next())
            reply_(e->bytes());
        scan_tail_ = !toc_.dripping();
    }
    return owed(bulk);
}

proto::DiskAct AkikoDrive::notices_(Instant now, BulkBytes bulk) noexcept {
    using akiko::PlayNotice;
    if (status_.akiko_rx_busy() || initialized_ != akiko::Handshake::Identified)
        return {};
    switch (notice_) {
        case PlayNotice::None:
            return {};
        case PlayNotice::Starting:
            if (now < notify_at_)
                return {};
            playend_(akiko::PlayEnd::Playing);
            break;
        case PlayNotice::Settling:
            notice_ = PlayNotice::Ended;
            return {};
        case PlayNotice::Ended:
            playend_(akiko::PlayEnd::Ended);
            playing_ = false;
            break;
        case PlayNotice::Failed:
            playend_(akiko::PlayEnd::Error);
            playing_ = false;
            break;
    }
    notice_ = PlayNotice::None;
    return owed(bulk);
}

proto::DiskAct AkikoDrive::cdda_(BulkBytes bulk) noexcept {
    if (!cdda_play_ || paused_ || !status_.cdda_request())
        return {};
    if (!disc_) {
        cdda_play_.reset();
        notice_ = akiko::PlayNotice::Failed;
        return {};
    }
    const Lba lba = cdda_play_->next;
    const Lba end = cdda_play_->end;
    if (tracks_().empty() || lba >= tracks_().back().start) {
        cdda_play_.reset();
        cdda_pos_ = lba;
        notice_ = akiko::PlayNotice::Settling;
        return {};
    }
    std::array<std::byte, svc::disc::kRawFrameBytes> buf{};

    if (!disc_->read_audio(lba, buf, CdDisc::Gap::Previous))
        buf.fill(std::byte{});
    pickup_.play(lba);
    cdda_play_->next = lba + proto::BlockCount{1};
    akiko::Subcode sub = akiko::subcode_channels(tracks_(), lba);
    svc::disc::SubcodeInterleaver{}.shape(sub);
    subcode_owed_ = sub;
    if (cdda_play_->next >= end) {
        cdda_play_.reset();
        cdda_pos_ = end;
        notice_ = akiko::PlayNotice::Settling;
    }
    pending_ = Pending::Audio;
    return cd_bus::write_words(cd_bridge::kCdda, buf, bulk);
}

proto::DiskAct AkikoDrive::sector_(Instant now, BulkBytes bulk) noexcept {
    const std::optional<akiko::SectorCounter> counter = std::exchange(counter_, std::nullopt);

    if (!counter || !read_ || !disc_ || !commands_.empty())
        return {};
    const Lba asked = read_->base + read_->run.total(*counter);
    if (read_->end && asked > *read_->end) {
        read_.reset();
        return {};
    }

    const bool at_end = read_->end && asked == *read_->end;
    const Lba lba = at_end ? asked.wrapping_prev() : asked;
    if (!CdDisc::data_at(tracks_(), lba)) {
        if (at_end)
            read_.reset();
        return {};
    }
    std::array<std::byte, svc::disc::kRawFrameBytes> buf{};
    const bool cached = prefetch_.holds(lba);
    if (prefetch_.get(*disc_, lba, buf) != akiko::AkikoPrefetch::Got::Sector)
        return {};

    if (!cached || now < read_->from)
        return {};
    pickup_.read(lba);
    akiko::Subcode sub = akiko::subcode_channels(tracks_(), lba);
    svc::disc::SubcodeInterleaver{}.shape(sub);
    subcode_owed_ = sub;
    tally_.sectors.add();

    pending_ = at_end ? Pending::LastSector : Pending::Write;
    return cd_bus::write_words(cd_bridge::kAkikoSector, buf, bulk);
}

proto::DiskAct AkikoDrive::command_(Instant now, BulkBytes bulk) noexcept {
    if (commands_.empty())
        return {};
    if (status_.akiko_rx_busy() || toc_.dripping() || scan_tail_ || now < commands_held_to_) {
        if (!std::exchange(front_deferred_, true))
            tally_.deferred.add();
        return {};
    }
    front_deferred_ = false;
    const std::optional<Command> c = commands_.pop();
    if (!c)
        return {};
    const std::span<const std::byte> bytes = infra::affine::first(std::span(c->bytes), c->len);
    const akiko::CommandByte head{std::to_integer<std::uint8_t>(bytes.front())};
    tally_.commands[head.tallied_as()].add();
    const std::optional<infra::ByteCount> need = akiko::frame_bytes(head.opcode());

    if (need
        && (c->len < *need
            || !akiko::FrameSum::of(infra::affine::first_clamped(bytes, *need)).holds()))
        cmd_bad_(*c, akiko::DriveStatus::kChecksum);
    else
        dispatch_(*c, now);
    return owed(bulk);
}

void AkikoDrive::reply_(std::span<const std::byte> payload) noexcept {
    Command r{};
    r.len = akiko::framed(payload, r.bytes);
    if (!r.len.empty())
        reply_owed_ = r;
}

void AkikoDrive::dispatch_(const Command& c, Instant now) noexcept {
    using akiko::Opcode;
    const akiko::CommandByte head{std::to_integer<std::uint8_t>(c.bytes[0])};
    switch (head.opcode()) {
        case Opcode::Nop:
            reply_(std::array<std::byte, 1>{head.wire_byte()});
            return;
        case Opcode::Stop:
            cmd_stop_(c);
            return;
        case Opcode::Pause:
            cmd_pause_(c, true);
            return;
        case Opcode::Unpause:
            cmd_pause_(c, false);
            return;
        case Opcode::Multi:
            cmd_multi_(c, now);
            return;
        case Opcode::Led:
            cmd_led_(c);
            return;
        case Opcode::Subq:
            cmd_subq_(c);
            return;
        case Opcode::Info:
            cmd_info_(c);
            return;
        case Opcode::Silent8:
        case Opcode::Silent9:
        case Opcode::SilentA:
            return;
        case Opcode::BadB:
        case Opcode::BadC:
        case Opcode::BadD:
        case Opcode::BadE:
        case Opcode::BadF:
            cmd_bad_(c, akiko::DriveStatus::kBadCommand);
            return;
    }
}

void AkikoDrive::cmd_info_(const Command& c) noexcept {
    std::array<std::byte, 20> r{};
    r[0] = c.bytes[0];
    r[1] = akiko::DriveStatus::kDoorClosed.wire_byte();
    std::ranges::transform(
        akiko::kFirmware,
        infra::affine::from(std::span(r), kInfoFirmwareAt).begin(),
        [](char ch) { return std::byte{static_cast<std::uint8_t>(ch)}; }
    );
    reply_(r);
    initialized_ = akiko::Handshake::Identified;

    if (!counts_resets_)
        media_push_pending_ = true;
}

void AkikoDrive::announce_(bool present) noexcept {
    reply_(
        std::array<std::byte, 2>{
            akiko::head_byte(akiko::Notify::MediaStatus),
            present ? akiko::kMediaPresent : akiko::kMediaAbsent
        }
    );
    if (tally_.media == infra::Tally{})
        tally_.first_media = tally_.passes;
    tally_.media.add();
}

void AkikoDrive::playend_(akiko::PlayEnd state) noexcept {
    const akiko::DriveStatus status = state == akiko::PlayEnd::Error ? akiko::DriveStatus::kError
        : state == akiko::PlayEnd::Playing
        ? akiko::DriveStatus::kPlaying.with(akiko::DriveStatus::kPlayStarted)
        : akiko::DriveStatus::kPlayEnd;
    const std::array<std::byte, 2> r{
        akiko::head_byte(akiko::Notify::PlayEnd),
        status.with(akiko::DriveStatus::kDoorClosed).wire_byte()
    };
    reply_(r);
}

void AkikoDrive::cmd_stop_(const Command& c) noexcept {
    const std::array<std::byte, 2> r{
        c.bytes[0],
        present_() ? akiko::DriveStatus::kPlayEnd.wire_byte()
                   : akiko::DriveStatus::kNoDisk.with(akiko::DriveStatus::kDoorClosed).wire_byte()
    };
    if (present_())
        flush_owed_ = true;
    halt_();
    reply_(r);
}

void AkikoDrive::cmd_pause_(const Command& c, bool pause) noexcept {
    const akiko::DriveStatus status = present_()
        ? (playing_ ? akiko::DriveStatus::kPlaying : akiko::DriveStatus::kPlayEnd)
              .with(akiko::DriveStatus::kDoorClosed)
        : akiko::DriveStatus::kNoDisk.with(akiko::DriveStatus::kDoorClosed);
    const std::array<std::byte, 2> r{c.bytes[0], status.wire_byte()};
    if (present_())
        paused_ = pause;
    if (pause) {
        end_scan_();
        notice_ = akiko::PlayNotice::None;
    }
    reply_(r);
}

void AkikoDrive::cmd_multi_(const Command& c, Instant now) noexcept {
    std::array<std::byte, 2> r{c.bytes[0], akiko::DriveStatus::kPlayEnd.wire_byte()};
    if (std::exchange(playing_, false)) {
        cdda_play_.reset();
        flush_owed_ = true;
    }
    paused_ = false;
    const std::byte rate = infra::affine::from(std::span(c.bytes), kMultiRateAt).front();
    pickup_.turn_at(
        (rate & kDoubleSpeed) != std::byte{} ? SectorRate::kDouble : SectorRate::kSingle
    );
    if (!present_()) {
        r[1] = akiko::DriveStatus::kDoorClosed.wire_byte();
        reply_(r);
        return;
    }
    const std::span<const std::byte> args = std::span(c.bytes).subspan(1);
    constexpr Lba kFirst = Lba{} + kRedBookPregap;
    const Lba start_msf = msf_frames(args.first<3>());
    const Lba end_msf = msf_frames(args.subspan<3, 3>());

    const std::optional<Lba> start = start_msf < kFirst ? std::nullopt
                                                        : std::optional{start_msf - kRedBookPregap};
    const std::optional<Lba> end = end_msf < kFirst ? std::nullopt
                                                    : std::optional{end_msf - kRedBookPregap};
    const std::byte mode = infra::affine::from(std::span(c.bytes), kMultiModeAt).front();
    if ((mode & kDataRead) != std::byte{}) {
        halt_();
        if (start)
            read_ = DataRead{
                .from = now + pickup_.seek_time(*start, speed_),
                .base = *start,
                .end = end
            };
        r[1] = akiko::DriveStatus::kPlayStarted.wire_byte();
    } else if (!start) {

        halt_();
        end_scan_();
        toc_.arm();
    } else {
        read_.reset();
        end_scan_();
        r[1] = akiko::DriveStatus::kPlayCommandStarting.wire_byte();
        play_(*start, end, now);
    }
    reply_(r);
}

void AkikoDrive::play_(Lba start, std::optional<Lba> end, Instant now) noexcept {
    cdda_play_.reset();
    if (!audio_at_(start)) {
        notice_ = akiko::PlayNotice::Failed;
        return;
    }
    playing_ = true;
    pickup_.play(start);
    if (!end || *end <= start) {
        cdda_pos_ = start;
        notice_ = akiko::PlayNotice::Settling;
        return;
    }
    cdda_play_ = CddaPlay{.next = start, .end = *end};
    notice_ = akiko::PlayNotice::Starting;
    notify_at_ = now + kPlayNotify;
}

void AkikoDrive::cmd_led_(const Command& c) noexcept {
    const std::byte byte = c.bytes[1];
    if ((byte & kLedStrobe) == std::byte{})
        return;
    led_on_ = (std::to_integer<unsigned>(byte) & 1u) != 0;
    const std::array<std::byte, 2> r{c.bytes[0], led_on_ ? std::byte{1} : std::byte{}};
    reply_(r);
}

void AkikoDrive::cmd_subq_(const Command& c) noexcept {
    const akiko::CommandByte head{std::to_integer<std::uint8_t>(c.bytes[0])};
    if (!disc_ || !playing_) {
        reply_(akiko::SubqReply::unknown(head).bytes());
        return;
    }
    const Lba at = cdda_play_ ? cdda_play_->next : cdda_pos_;
    reply_(akiko::SubqReply::of(head, akiko::q_position(tracks_(), at)).bytes());
}

void AkikoDrive::cmd_bad_(const Command& c, akiko::DriveStatus err) noexcept {
    const akiko::CommandByte head{std::to_integer<std::uint8_t>(c.bytes[0])};
    const std::array<std::byte, 2> r{
        head.error_echo().wire_byte(),
        err.with(akiko::DriveStatus::kDoorClosed).wire_byte()
    };
    reply_(r);
}

void AkikoDrive::load_lost_() noexcept {
    verify_due_.reset();
    save_load_ = SaveLoad::Unproven;
    tally_.save_load_failures.add();
}

proto::DiskAct AkikoDrive::load_nvram_(
    std::string_view path,
    Instant now,
    BulkBytes bulk
) noexcept {
    verify_due_.reset();
    const auto there = vfs_.probe().presence(path);
    if (!there) {
        load_lost_();
        return {};
    }
    if (*there == Presence::Absent)
        return {};

    const auto image = svc::read_bounded(vfs_, path, kNvramBytes + 1);
    if (!image) {
        load_lost_();
        return {};
    }
    if (image->size() != kNvramBytes)
        return {};
    save_load_ = SaveLoad::Unproven;
    (void)verify_path_.assign(path);
    verify_due_ = now + kVerifyAfter;
    return written_(cd_bus::write_words(cd_bridge::kAkikoNvram, *image, bulk));
}

proto::DiskAct AkikoDrive::dump_(Dump why) noexcept {
    dump_for_ = why;
    pending_ = Pending::NvramDump;
    return cd_bus::read_bytes(cd_bridge::kAkikoNvram, infra::ByteCount{kNvramBytes});
}

void AkikoDrive::dumped_(std::span<const std::byte> image) noexcept {
    switch (dump_for_) {
        case Dump::Verify: {

            if (!std::exchange(verify_due_, std::nullopt) || save_load_ != SaveLoad::Unproven)
                return;
            const std::optional<std::vector<std::byte>> expected = read_exact(
                vfs_,
                verify_path_.view(),
                kNvramBytes
            );
            if (!expected || !std::ranges::equal(*expected, image)) {

                if (reloading_ || !counts_resets_)
                    tally_.save_load_failures.add();
                return;
            }
            reloading_ = false;
            save_load_ = SaveLoad::Settled;
            unsaved_ = false;
            return;
        }
        case Dump::Store:
            read_out_.emplace(
                NvramRead{.resets = status_.guest_resets(), .dirty = status_.akiko_nvram_dirty()}
            );
            std::ranges::copy(image, read_out_->image.begin());
            return;
    }
}

SavePath AkikoDrive::save_file_() const noexcept {
    return save_path_.empty() ? cd32_shared_save_path() : save_path_;
}

AkikoDrive::Answer AkikoDrive::judged_() const noexcept {
    if (!read_out_ || read_out_->resets != status_.guest_resets())
        return Answer::Cut;

    const bool doubted = !read_out_->dirty && one_value(read_out_->image);
    const bool written = status_.akiko_nvram_dirty();
    if (!doubted)
        return written ? Answer::Cut : Answer::Whole;
    if (!counts_resets_)
        return written ? Answer::Cut : Answer::Doubted;

    if (written && store_to_ == save_file_())
        return Answer::Cut;

    const bool wrote_since = written && read_out_->seen_down;
    return read_out_->guest_ran || wrote_since ? Answer::Whole : Answer::Doubted;
}

proto::DiskAct AkikoDrive::store_(Instant now) noexcept {
    const SavePath to = *store_to_;
    const bool owed = to.empty() ? status_.akiko_nvram_dirty() : unsaved_;
    const Answer answer = judged_();
    if (owed && answer == Answer::Cut) {
        read_out_.reset();
        if (now < read_again_at_)
            return {};
        read_again_at_ = now + kReadAgain;
        return dump_(Dump::Store);
    }

    if (owed && answer == Answer::Doubted && counts_resets_ && !leaving_)
        return {};
    const bool stored = !owed || (answer == Answer::Whole && save_(to.view(), read_out_->image));

    if (stored || to != save_file_())
        unsaved_ = status_.akiko_nvram_dirty();
    store_to_.reset();
    read_out_.reset();
    read_again_at_ = {};
    return {};
}

bool AkikoDrive::save_(std::string_view path, std::span<const std::byte> image) noexcept {
    const auto unread = [this] {
        tally_.save_failures.add();
        return false;
    };
    const auto there = vfs_.probe().presence(path);
    if (!there)
        return unread();
    std::optional<std::vector<std::byte>> disk;
    if (*there == Presence::Present) {

        auto got = svc::read_bounded(vfs_, path, kNvramBytes + 1);
        if (!got)
            return unread();
        if (got->size() == kNvramBytes)
            disk = std::move(*got);
    }
    if (disk) {
        if (std::ranges::equal(*disk, image))
            return true;
        const auto entries = [](std::span<const std::byte> b) {
            return std::ranges::count_if(infra::affine::from(b, kCascadeFrom), [](std::byte x) {
                return x != std::byte{};
            });
        };
        if ((entries(image) == 0 && entries(*disk) > 0)
            || (one_value(image) && !one_value(*disk))) {
            tally_.save_erases_refused.add();
            return false;
        }
    }
    const bool written = writer_.replace_file(path, image).has_value();
    (written ? tally_.saves_written : tally_.save_failures).add();
    return written;
}

}
