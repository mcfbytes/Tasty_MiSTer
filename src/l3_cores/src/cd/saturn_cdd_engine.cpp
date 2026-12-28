// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/cd/saturn_cdd_engine.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <optional>

#include "cd_core_detail.h"
#include "cores/cd/saturn_seek.h"
#include "infra/prelude.h"
#include "proto/aux_value.h"

namespace mister::cores::cd {

namespace {

constexpr std::size_t kStatusWords = SaturnCddFrame::kBytes / 2;

constexpr std::uint8_t kAbsentTrack = 0xAA;
constexpr std::size_t kHeaderBytes = 16;
constexpr std::size_t kRingHeaderBytes = 12;

constexpr std::byte kCartTag{0xA1};
constexpr proto::AuxValue kCartAt{SaturnCddEngine::kBootHeaderBytes};

}

void SaturnCddEngine::reset_status_() noexcept {

    stat_.set_status(StatusCode::Open);
    for (std::size_t i = 1; i <= 9; ++i)
        stat_.bytes[i] = 0;
    stat_.set(StatField::Checksum, 0);
    stat_.seal();
}

Ex<void> SaturnCddEngine::do_accept(const CdCommandWords& cmd, CdDialectPorts& p) {

    comm_.load(cmd);
    command_exec_(p.disc);
    return {};
}

void SaturnCddEngine::command_exec_(LentDisc& disc) noexcept {
    const svc::disc::Toc& toc = disc.geom.toc;
    const SaturnCddFrame::Comm cmd = comm_.comm();
    HeadLba cmd_head = cmd.head;
    std::uint32_t cmd_idx = cmd.index;
    svc::TrackNumber cmd_tno = cmd.track;

    constexpr std::uint32_t kIndexNum = 2;
    if (cmd_tno != svc::TrackNumber{}
        && cmd_idx > kIndexNum
        && toc.last.contains(cmd_tno.index())) {
        cmd_idx -= kIndexNum;
        const svc::TrackIndex next = cmd_tno.index() + svc::TrackCount{1};
        cmd_tno = next.number();
        cmd_head = start_of_(next);
    }
    const HeadLba head = cmd_head + offset_by_index_(cmd_tno, cmd_idx, disc.geom);
    const std::int32_t speed = cmd.speed == 1 ? 1 : 2;

    if (!cmd.command) {
        pend_.seek_pend = false;
        pend_.read_pend = false;
        pend_.pause_pend = false;
    } else {
        switch (*cmd.command) {
            case Opcode::SeekRing:
                seek_lba_ = head;
                track_ = track_by_lba_(seek_lba_, disc.geom);
                index_ = index_by_lba_(track_, seek_lba_);
                pend_.seek_ring = true;
                pend_.read_pend = false;
                pend_.pause_pend = false;
                speed_ = speed;
                break;
            case Opcode::Toc:
                toc_pos_ = 0;
                pend_.read_toc = true;
                speed_ = speed;
                break;
            case Opcode::Stop:
                pend_.stop_pend = true;
                pend_.read_pend = false;
                break;
            case Opcode::Read: {
                const HeadLba lba_old = lba_;
                seek_lba_ = head - saturn::kReadHeadLead;
                lba_ = seek_lba_;
                track_ = track_by_lba_(seek_lba_, disc.geom);
                index_ = index_by_lba_(track_, seek_lba_);
                pend_.read_pend = true;
                pend_.seek_pend = true;
                const HeadMove move{lba_old - saturn::kSeekOriginLead, head};
                const bool cross_track = track_by_lba_(move.from, disc.geom)
                    != track_by_lba_(head, disc.geom);
                seek_delay_ = saturn::seek_delay_ticks(move, cross_track);
                pend_.pause_pend = false;
                speed_ = speed;
                audio_first_ = true;
                if (read_skips_seek_)
                    pend_.seek_pend = false;
                prime_(disc);
                break;
            }
            case Opcode::Pause:
                pend_.pause_pend = true;
                pend_.seek_pend = false;
                pend_.read_pend = false;
                break;
            case Opcode::Seek: {
                const HeadLba lba_old = lba_;
                seek_lba_ = head;
                lba_ = seek_lba_;
                track_ = track_by_lba_(seek_lba_, disc.geom);
                index_ = index_by_lba_(track_, seek_lba_);
                pend_.seek_pend = true;
                const HeadMove move{lba_old - saturn::kSeekOriginLead, head};
                const bool cross_track = track_by_lba_(move.from, disc.geom)
                    != track_by_lba_(head, disc.geom);
                seek_delay_ = saturn::seek_delay_ticks(move, cross_track);
                pend_.final_read = pend_.read_pend;
                pend_.read_pend = false;
                pend_.pause_pend = false;
                speed_ = speed;
                prime_(disc);
                break;
            }
            case Opcode::Nop:
                break;
        }
    }

    if (!comm_.checksum_ok())
        stats_.crc_faults.add();
}

Ex<void> SaturnCddEngine::do_tick(CdDialectPorts& p) {

    process_(p.disc.geom);
    std::array<hal::LinkWord, kStatusWords> words{};
    for (std::size_t i = 0; i < words.size(); ++i)
        words[i] = stat_.word(i);
    auto status = send_status_words_(words, p.link);
    auto upd = update_(p);
    if (!status)
        return status;
    return upd;
}

void SaturnCddEngine::fill_position_(
    StatusCode code,
    std::uint8_t q,
    bool pause_msf,
    const svc::disc::DiscGeometry& geom
) noexcept {
    const svc::disc::Toc& toc = geom.toc;
    const Msf amsf = stock_msf_of(lba_ + kPregapSectors);
    const SectorCount rel = lba_ - start_of_(track_);
    Msf msf{};
    if (pause_msf) {
        msf = stock_msf_of(rel.magnitude() + kPregapSectors);
    } else if (lba_ < HeadLba{}) {
        msf = stock_msf_of(HeadLba{} - lba_);
    } else {
        msf = stock_msf_of(rel);
    }
    stat_.set_status(code);
    stat_.set(StatField::Control, static_cast<std::uint8_t>(q | 0x01));
    stat_.set(
        StatField::Track,
        lba_ < head_of(toc.end) + kPregapSectors ? bcd(track_.number()) : kAbsentTrack
    );
    stat_.set(StatField::Index, lba_ < HeadLba{} ? 0x00 : bcd(index_));
    stat_.set(StatField::Minute, bcd(msf.m));
    stat_.set(StatField::Second, bcd(msf.s));
    stat_.set(StatField::Frame, bcd(msf.f));
    stat_.set(StatField::Zero, 0x00);
    stat_.set(StatField::AbsMinute, bcd(amsf.m));
    stat_.set(StatField::AbsSecond, bcd(amsf.s));
    stat_.set(StatField::AbsFrame, bcd(amsf.f));
}

void SaturnCddEngine::process_(const svc::disc::DiscGeometry& geom) noexcept {

    const svc::disc::Toc& toc = geom.toc;
    std::uint8_t q = lba_ < head_of(toc.end) && is_data_(track_, geom) ? 0x40 : 0x00;

    if (lid_open_) {
        state_ = State::Open;
        stat_.park(StatusCode::Open);
    } else if (pend_.read_toc) {
        state_ = State::ReadToc;
        Msf msf{0, 2, 0};
        std::uint8_t idx = 0;
        if (toc_pos_ < 0x100) {
            const svc::TrackIndex row = svc::TrackIndex::truncating(toc_pos_);
            HeadLba at = start_of_(row) + kPregapSectors;
            if (toc_at_index1_)
                at += offset_by_index_(row.number(), 1, geom);
            msf = stock_msf_of(at);
            idx = bcd(row.number());
            q = is_data_(row, geom) ? 0x40 : 0x00;
            ++toc_pos_;
            if (!toc.last.contains(svc::TrackIndex::truncating(toc_pos_)))
                toc_pos_ = 0x100;
        } else {
            if (toc_pos_ == 0x100) {
                msf = {1, 0, 0};
                idx = 0xA0;
                q = is_data_(svc::TrackIndex{}, geom) ? 0x40 : 0x00;
            } else if (toc_pos_ == 0x101) {
                msf = toc.last.as_toc_minute();
                idx = 0xA1;
                q = is_data_(toc.last.last_index(), geom) ? 0x40 : 0x00;
            } else if (toc_pos_ == 0x102) {
                msf = stock_msf_of(head_of(toc.end) + kPregapSectors);
                idx = 0xA2;
                q = 0x00;
                pend_.read_toc = false;
            }
            ++toc_pos_;
        }
        stat_.set_status(StatusCode::Toc);
        stat_.set(StatField::Control, static_cast<std::uint8_t>(q | 0x01));
        stat_.set(StatField::Track, 0x00);
        stat_.set(StatField::Index, idx);
        stat_.set(StatField::Minute, 0x00);
        stat_.set(StatField::Second, 0x00);
        stat_.set(StatField::Frame, 0x00);
        stat_.set(StatField::Zero, 0x00);
        stat_.set(StatField::AbsMinute, bcd(msf.m));
        stat_.set(StatField::AbsSecond, bcd(msf.s));
        stat_.set(StatField::AbsFrame, bcd(msf.f));
    } else if (pend_.seek_pend) {
        state_ = pend_.final_read ? State::Read : State::Seek;
        fill_position_(StatusCode::Seek, q, false, geom);
        seek_delay_.spend();
        if (!seek_delay_.owed())
            pend_.seek_pend = false;
        pend_.final_read = false;
    } else if (pend_.seek_ring || pend_.seek_ring2) {

        state_ = State::SeekRing;
        const auto fad = SaturnCddFrame::fad_bytes(lba_);
        const bool second = !pend_.seek_ring;
        stat_.seek_ring(second ? RingPhase::Second : RingPhase::First, fad);
        if (seek_ring_time_ != 0) {
            --seek_ring_time_;
        } else {
            if (second) {
                pend_.seek_ring2 = false;
            } else {
                pend_.seek_ring = false;
                pend_.seek_ring2 = true;
            }
            seek_ring_time_ = 1;
        }
    } else if (pend_.read_pend) {
        state_ = State::Read;
        fill_position_(StatusCode::Data, q, false, geom);
    } else if (pend_.pause_pend) {
        state_ = State::Idle;
        fill_position_(StatusCode::Idle, q, true, geom);
        pend_.pause_pend = false;
    } else if (pend_.stop_pend) {
        state_ = State::Stop;
        stat_.park(StatusCode::Stop);
        pend_.stop_pend = false;
    } else {
        state_ = State::Idle;
        fill_position_(StatusCode::Idle, q, true, geom);
    }
    stat_.seal();
}

Ex<void> SaturnCddEngine::update_(CdDialectPorts& p) {

    switch (state_) {
        case State::Idle:
            lba_ += SectorCount{1};
            if (lba_ > seek_lba_ + SectorCount{4})
                lba_ -= SectorCount{4};
            retrack_(p.disc.geom);
            break;
        case State::Open:
        case State::ReadToc:
            break;
        case State::Read: {
            auto r = read_pass_(p);
            if (!r)
                return std::unexpected(r.error());
            return {};
        }
        case State::Stop:
            retrack_(p.disc.geom);
            break;
        case State::Seek:
            if (!pend_.seek_pend)
                lba_ = seek_lba_;
            retrack_(p.disc.geom);
            break;
        case State::SeekRing:
            lba_ = seek_lba_;
            retrack_(p.disc.geom);
            break;
    }
    stats_.idle_ticks.add();
    return {};
}

Ex<SaturnCddEngine::Sent> SaturnCddEngine::read_pass_(CdDialectPorts& p) {
    const svc::disc::Toc& toc = p.disc.geom.toc;
    Ex<Sent> sent = Sent::Yes;
    if (lba_ >= head_of(toc.end)) {
        auto r = ring_sector_send_(p);
        if (!r)
            sent = std::unexpected(r.error());
    } else if (is_data_(track_, p.disc.geom)) {

        sent = data_sector_send_(p);
    } else {
        sent = audio_sector_send_(p);
        if (sent && *sent == Sent::Yes)
            audio_first_ = false;
    }
    if (sent && *sent == Sent::Declined) {
        declines_.add();
        return sent;
    }
    lba_ += SectorCount{1};
    retrack_(p.disc.geom);
    seek_lba_ = lba_;
    prime_(p.disc);
    return sent;
}

Ex<SaturnCddEngine::Sent> SaturnCddEngine::data_sector_send_(CdDialectPorts& p) {
    const HeadLba at = lba_ >= HeadLba{} ? lba_ : HeadLba{};
    const std::optional<svc::disc::Lba> lba = at.readable();
    if (!lba)
        return Sent::Declined;

    const std::optional<svc::disc::SectorHeader> header = data_header_(p.disc.geom);
    const std::span<std::uint8_t> dst(sec_);
    const svc::disc::DiscTake got = p.disc.reads.take(
        svc::disc::DiscAsk{.form = svc::disc::DiscForm::RawFrame, .lba = *lba, .header = header},
        std::as_writable_bytes(dst)
    );
    if (!got.is_bytes()) {
        if (!got.is_failed())
            return Sent::Declined;
        stats_.substitutes.add();

        if (header)
            header->write(
                std::as_writable_bytes(std::span(sec_).first<svc::disc::SectorHeader::kBytes>())
            );
    }

    const bool boot = sec_[12] == 0x00 && sec_[13] == 0x02 && sec_[14] == 0x00 && sec_[15] == 0x01;
    if (!window_)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    if (auto w = window_->write(
            data_ring_.write().byte_offset(),
            std::as_bytes(std::span<const std::uint8_t>(sec_))
        );
        !w) {
        return std::unexpected(w.error());
    }
    data_ring_.advance_write();
    const SaturnSlotRing::Slot read_slot = data_ring_.take_read();
    const SaturnModeWord mode = (speed_ == 2 ? SaturnModeWord::speed_double() : SaturnModeWord{})
                                    .with(boot ? SaturnModeWord::boot() : SaturnModeWord{})
                                    .with_slot(read_slot);
    stats_.data_sectors.add();
    if (auto r = send_mode_(mode, p.link); !r)
        return std::unexpected(r.error());
    return Sent::Yes;
}

Ex<SaturnCddEngine::Sent> SaturnCddEngine::audio_sector_send_(CdDialectPorts& p) {

    const bool first = audio_first_;
    const std::size_t count = first ? 2 : 1;
    for (std::size_t k = 0; k < count; ++k) {
        const HeadLba want = lba_ + SectorCount{first ? static_cast<std::int32_t>(k) : 1};
        if (aud_[k].lba == want)
            continue;
        if (const std::optional<svc::disc::Lba> at = want.readable()) {
            const std::span<std::uint8_t> dst(aud_[k].data);
            const svc::disc::DiscTake got = p.disc.reads.take(
                svc::disc::DiscAsk{.form = svc::disc::DiscForm::RawFrame, .lba = *at},
                std::as_writable_bytes(dst)
            );
            if (!got.is_bytes()) {
                if (!got.is_failed())
                    return Sent::Declined;
                stats_.substitutes.add();
            }
        } else {
            stats_.substitutes.add();
        }
        aud_[k].lba = want;
    }
    if (!window_)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 1});
    if (first)
        audio_ring_.rewind();
    SaturnSlotRing::Slot at = audio_ring_.write();
    for (std::size_t k = 0; k < count; ++k) {
        if (auto w = window_->write(
                at.byte_offset(),
                std::as_bytes(std::span<const std::uint8_t>(aud_[k].data))
            );
            !w) {
            return std::unexpected(w.error());
        }
        at = at.next();
    }
    aud_[0].lba.reset();
    aud_[1].lba.reset();
    if (first)
        audio_ring_.skip_write();
    audio_ring_.advance_write();
    const SaturnSlotRing::Slot read_slot = audio_ring_.take_read();
    const SaturnModeWord mode = SaturnModeWord::cdda().with_slot(read_slot);
    stats_.cdda_sectors.add(infra::Tally{static_cast<std::uint32_t>(count)});
    if (auto r = send_mode_(mode, p.link); !r)
        return std::unexpected(r.error());
    return Sent::Yes;
}

Ex<void> SaturnCddEngine::ring_sector_send_(CdDialectPorts& p) {

    const Msf msf = stock_msf_of(lba_ + kPregapSectors);
    const std::uint8_t header[kRingHeaderBytes] =
        {bcd(msf.m), bcd(msf.s), bcd(msf.f), 0x02, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00, 0x28, 0x00};
    saturn::fill_ring_body(std::span<std::uint8_t, svc::disc::kRawFrameBytes>(sec_));
    std::memcpy(sec_ + saturn::kRingBodyFirst, header, kRingHeaderBytes);
    std::memset(sec_ + saturn::kRingBodyLast, 0, svc::disc::kRawFrameBytes - saturn::kRingBodyLast);
    if (!window_)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 2});
    const std::span<const std::uint8_t> body(
        sec_ + saturn::kRingBodyFirst,
        svc::disc::kRawFrameBytes - saturn::kRingBodyFirst
    );
    if (auto w = window_->write(saturn::kRingBodyFirst, std::as_bytes(body)); !w) {
        return std::unexpected(w.error());
    }
    stats_.data_sectors.add();
    const SaturnModeWord mode = (speed_ == 2 ? SaturnModeWord::speed_double() : SaturnModeWord{})
                                    .with(SaturnModeWord::ring());
    return send_mode_(mode, p.link);
}

Ex<void> SaturnCddEngine::send_mode_(SaturnModeWord mode, ICdLink& link) {

    const auto bytes = mode.wire_bytes();
    return link.send_data(io_.data, std::as_bytes(std::span<const std::uint8_t>(bytes)));
}

void SaturnCddEngine::prime_(LentDisc& disc) noexcept {

    const svc::disc::Toc& toc = disc.geom.toc;
    if (lba_ >= head_of(toc.end))
        return;
    const HeadLba at = lba_ >= HeadLba{} ? lba_ : HeadLba{};
    if (is_data_(track_, disc.geom)) {

        if (const std::optional<svc::disc::Lba> lba = at.readable()) {
            disc.reads.hint(
                svc::disc::DiscAsk{
                    .form = svc::disc::DiscForm::RawFrame,
                    .lba = *lba,
                    .header = data_header_(disc.geom)
                }
            );
        }
        return;
    }
    const HeadLba first = audio_first_ ? lba_ : lba_ + SectorCount{1};
    for (HeadLba at2 = first; at2 <= lba_ + SectorCount{1}; at2 += SectorCount{1}) {
        if (const std::optional<svc::disc::Lba> lba = at2.readable()) {
            disc.reads.hint(svc::disc::DiscAsk{.form = svc::disc::DiscForm::RawFrame, .lba = *lba});
        }
    }
}

SaturnCddEngine::Header SaturnCddEngine::take_header_(LentDisc& disc) noexcept {

    const svc::disc::Toc& toc = disc.geom.toc;
    if (toc.last == svc::TrackCount{})
        return Header::Unread;
    const bool cooked = toc.tracks[svc::TrackIndex{}].sector_size == svc::disc::kUserDataBytes;
    const svc::disc::DiscForm form = cooked ? svc::disc::DiscForm::UserData
                                            : svc::disc::DiscForm::RawFrame;
    const std::span<std::uint8_t> dst = cooked
        ? std::span<std::uint8_t>(sec_, svc::disc::kUserDataBytes)
        : std::span<std::uint8_t>(sec_);
    const svc::disc::DiscAsk ask{.form = form, .lba = svc::disc::Lba{0}};
    if (const svc::disc::DiscTake got = disc.reads.take(ask, std::as_writable_bytes(dst));
        !got.is_bytes()) {
        if (!got.is_failed())
            return Header::Unread;
        stats_.substitutes.add();
        return Header::Unreadable;
    }
    std::memcpy(header_, sec_ + (cooked ? 0 : kHeaderBytes), kBootHeaderBytes);
    const std::span<const std::uint8_t> h(header_);
    toc_at_index1_ = quirk_matches(row_.quirks, CdQuirk::TocStartsAtIndex1, h);
    read_skips_seek_ = quirk_matches(row_.quirks, CdQuirk::ReadSkipsSeek, h);
    return Header::Home;
}

bool SaturnCddEngine::do_descriptor_ready(LentDisc& disc) {
    if (header_state_ == Header::Unread)
        header_state_ = take_header_(disc);
    return header_state_ != Header::Unread;
}

Ex<CdEngine::DiscDescriptor> SaturnCddEngine::do_disc_descriptor(
    std::span<std::byte, kMaxDescriptorBytes> out,
    LentDisc& disc,
    const proto::LinkOp::StageDiscPayload& facts
) {
    const std::array<std::byte, kCartTailBytes> tail{proto::wire_byte(facts.ram_cart), kCartTag};
    if (!facts.facts_only) {
        if (!disc.geom.mounted)
            return std::unexpected(Error{Errc::core_load, ERR_SITE(), 0});
        if (!do_descriptor_ready(disc))
            return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    if (facts.facts_only || header_state_ == Header::Unreadable) {
        std::ranges::copy(tail, out.begin());
        return DiscDescriptor{.bytes = out.first<kCartTailBytes>(), .at = kCartAt};
    }
    std::memcpy(out.data(), header_, kBootHeaderBytes);
    std::ranges::copy(tail, out.subspan<kBootHeaderBytes>().begin());
    return DiscDescriptor{.bytes = out.first<kBootHeaderBytes + kCartTailBytes>()};
}

void SaturnCddEngine::do_notify_disc(bool loaded, LentDisc& disc) noexcept {

    toc_at_index1_ = false;
    read_skips_seek_ = false;
    header_state_ = Header::Unread;
    stock_toc_.learn(disc.geom);
    if (!loaded) {
        do_reset_machine();
        return;
    }
    lid_open_ = false;
    pend_.stop_pend = true;
    if (disc.geom.toc.last != svc::TrackCount{}) {
        disc.reads.hint(
            svc::disc::DiscAsk{
                .form = disc.geom.toc.tracks[svc::TrackIndex{}].sector_size
                        == svc::disc::kUserDataBytes
                    ? svc::disc::DiscForm::UserData
                    : svc::disc::DiscForm::RawFrame,
                .lba = svc::disc::Lba{0}
            }
        );
    }
}

void SaturnCddEngine::do_reset_machine() noexcept {

    state_ = State::Open;
    lid_open_ = true;
    pend_.reset();
    track_ = svc::TrackIndex{};
    lba_ = HeadLba{};
    seek_lba_ = HeadLba{};
    speed_ = 0;
    audio_first_ = false;
    aud_[0].lba.reset();
    aud_[1].lba.reset();
    reset_status_();
}

bool SaturnCddEngine::do_streaming(const svc::disc::DiscGeometry&) const noexcept {

    return !lid_open_
        && !pend_.read_toc
        && !pend_.seek_pend
        && !pend_.seek_ring
        && !pend_.seek_ring2
        && pend_.read_pend;
}

CdEngine::DriveView SaturnCddEngine::do_drive_view(
    const svc::disc::DiscGeometry& geom
) const noexcept {
    const bool is_data = is_data_(track_, geom);
    return DriveView{
        .state = drive_state_(is_data),
        .track = track_,
        .lba = lba_,
        .audio_lba = lba_,
        .is_data = is_data
    };
}

CdDriveState SaturnCddEngine::drive_state_(bool is_data) const noexcept {
    switch (state_) {
        case State::Idle:
            return CdDriveState::Stopped;
        case State::Open:
            return CdDriveState::Open;
        case State::ReadToc:
            return CdDriveState::Toc;
        case State::Read:
            return is_data ? CdDriveState::Reading : CdDriveState::Playing;
        case State::Stop:
            return CdDriveState::Stopped;
        case State::Seek:
        case State::SeekRing:
            return CdDriveState::Seeking;
    }
    return CdDriveState::Stopped;
}

void SaturnCddEngine::retrack_(const svc::disc::DiscGeometry& geom) noexcept {
    track_ = track_by_lba_(lba_, geom);
    index_ = index_by_lba_(track_, lba_);
}

svc::TrackIndex SaturnCddEngine::track_by_lba_(
    HeadLba lba,
    const svc::disc::DiscGeometry& geom
) const noexcept {

    return track_scan(geom.toc, lba);
}

std::uint32_t SaturnCddEngine::index_by_lba_(svc::TrackIndex track, HeadLba lba) const noexcept {

    return lba < start_of_(track) ? 0 : 1;
}

SectorCount SaturnCddEngine::offset_by_index_(
    svc::TrackNumber tno,
    std::uint32_t idx,
    const svc::disc::DiscGeometry& geom
) const noexcept {

    const svc::TrackCount last = geom.toc.last;
    svc::TrackIndex t = tno == svc::TrackNumber{} ? svc::TrackIndex{} : tno.index();
    if (!last.contains(t))
        t = last.next_index();
    if (idx != 1)
        return SectorCount{};
    return stock_toc_.index1_of(t);
}

HeadLba SaturnCddEngine::start_of_(svc::TrackIndex track) const noexcept {
    return stock_toc_.start_of(track);
}

bool SaturnCddEngine::is_data_(
    svc::TrackIndex track,
    const svc::disc::DiscGeometry& geom
) const noexcept {
    const svc::disc::Toc& toc = geom.toc;
    return toc.last.contains(track) && toc.tracks[track].type != svc::disc::TrackType::Cdda;
}

std::uint32_t SaturnCddEngine::sector_size_(
    svc::TrackIndex track,
    const svc::disc::DiscGeometry& geom
) const noexcept {
    const svc::disc::Toc& toc = geom.toc;
    return toc.last.contains(track) ? toc.tracks[track].sector_size : 0u;
}

std::optional<svc::disc::SectorHeader> SaturnCddEngine::data_header_(
    const svc::disc::DiscGeometry& geom
) const noexcept {

    if (sector_size_(track_, geom) != svc::disc::kUserDataBytes && lba_ >= start_of_(track_))
        return std::nullopt;
    const Msf msf = stock_msf_of(lba_ + kPregapSectors);
    return svc::disc::SectorHeader::mode1_at(Msf{bcd(msf.m), bcd(msf.s), bcd(msf.f)});
}

}
