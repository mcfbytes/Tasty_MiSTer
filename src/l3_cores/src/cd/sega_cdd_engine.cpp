// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/cd/sega_cdd_engine.h"
#include "infra/span_cut.h"

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>

#include "cd_core_detail.h"
#include "cores/cd/cd_command_words.h"
#include "cores/cd/cd_head_prime.h"
#include "cores/cd_msf.h"
#include "cores/cd/cdwire.h"
#include "cores/cd/sega_frame_word.h"
#include "infra/byte_view.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::cores::cd {

namespace {

constexpr std::int32_t kCdScanSpeed = 30;

constexpr std::size_t kDataHeaderAt = 12;
constexpr std::size_t kDataHeaderBytes = 4;
constexpr std::size_t kUserDataAt = 16;

constexpr std::size_t kSubcodeFrameBytes = svc::disc::kSubcodeBytes + 2;

constexpr std::int64_t kSeekTicksPerSpan = 120;
constexpr std::int64_t kSeekSpanSectors = 270000;
constexpr PollTicks::Rate kSeekRate{SectorCount{kSeekSpanSectors / kSeekTicksPerSpan}};
static_assert(kSeekSpanSectors % kSeekTicksPerSpan == 0);

constexpr PollTicks kPlayBiasTicks{11};
constexpr PollTicks kSubCommandGateTicks{3};

[[nodiscard]] PollTicks seek_latency_ticks(SectorCount distance) noexcept {
    return PollTicks::of_travel(distance.magnitude(), kSeekRate);
}

}

SegaCddEngine::Comm SegaCddEngine::Comm::of(SegaFrameWord frame) noexcept {
    Comm out;
    out.opcode_ = detail::sega_command_of(frame.nibble(kOpcodeNibble));
    out.toc_submode_ = detail::toc_submode_of(frame.nibble(kTocSubmodeNibble));
    for (std::size_t slot = 0; slot < out.digits_.size(); ++slot) {
        const unsigned tens = frame.nibble(kBcd0TensNibble + 2 * slot);
        const unsigned ones = frame.nibble(kBcd0TensNibble + 2 * slot + 1);
        out.digits_[slot] = static_cast<std::uint8_t>(tens * 10u + ones);
    }
    return out;
}

void SegaCddEngine::do_notify_disc(bool loaded, const svc::disc::DiscGeometry&) noexcept {

    st_.loaded = loaded;
    st_.status = loaded ? SegaCddStatus::Stop : SegaCddStatus::NoDisc;
    if (loaded)
        st_.latency = kLoadSettleTicks;
}

bool SegaCddEngine::do_streaming(const svc::disc::DiscGeometry& geom) const noexcept {

    if (st_.status != SegaCddStatus::Play || st_.latency.owed())
        return false;
    const svc::disc::Toc& toc = geom.toc;
    if (!toc.last.contains(st_.track))
        return false;
    const bool cdda = toc.tracks[st_.track].type == TrackType::Cdda;

    return row_.stream_on_data_track ? !cdda : cdda;
}

Ex<void> SegaCddEngine::do_push_sector(CdDialectPorts& p) {
    if (st_.status != SegaCddStatus::Play
        || st_.latency.owed()
        || !p.geom.toc.last.contains(st_.track)) {
        return {};
    }
    return send_sector_(p);
}

Ex<void> SegaCddEngine::do_accept(const CdCommandWords& cmd, CdDialectPorts& p) {

    if (take_reset_request() || cmd.words[0] == cdwire::kSegaResetWord)
        do_reset_machine();

    speed_index_ = cdwire::sega_speed_index(cmd.words[2]);
    const std::uint64_t c = cdwire::sega_compose(
        std::span<const hal::LinkWord>(cmd.words).first<3>()
    );
    if (!cdwire::sega_command_ok(c, row_.crc_start)) {
        stats_.crc_faults.add();
    }
    command_exec_(Comm::of(SegaFrameWord{c}), p.geom);
    st_.has_command = true;
    return {};
}

Ex<void> SegaCddEngine::do_tick(CdDialectPorts& p) {

    if (st_.has_command) {
        const auto words = st_.stat.wire_words(
            st_.is_data,
            row_.crc_start,
            row_.status_carries_is_data
        );
        if (auto r = send_status_words_(words, p.link); !r)
            return r;
        st_.has_command = false;
    }
    return update_(p);
}

bool SegaCddEngine::can_send_ready_(TrackType type, bool skip_mode1, ICdLink& link) {

    if (skip_mode1 && type == TrackType::Mode1)
        return true;
    const auto selector = cdwire::sega_send_data_query(type, skip_mode1);

    if (!selector)
        return true;
    return link.can_send_data(*selector);
}

Ex<void> SegaCddEngine::update_(CdDialectPorts& p) {
    auto& m = st_;
    const svc::disc::Toc& toc = p.geom.toc;

    if (m.status == SegaCddStatus::Stop
        || m.status == SegaCddStatus::Tray
        || m.status == SegaCddStatus::Open) {

        if (m.latency.owed()) {
            m.latency.spend();
            return {};
        }
        if (!m.loaded)
            m.status = SegaCddStatus::NoDisc;
        return {};
    }
    if (m.status == SegaCddStatus::Seek) {
        if (m.latency.owed()) {
            m.latency.spend();
            return {};
        }
        m.status = SegaCddStatus::Pause;
        return {};
    }
    if (m.status == SegaCddStatus::Play) {
        if (m.latency.owed()) {
            m.latency.spend();
            return {};
        }
        if (!toc.last.contains(m.track)) {
            m.status = SegaCddStatus::End;
            return {};
        }
        return send_sector_(p);
    }
    if (m.status == SegaCddStatus::Scan) {
        m.lba += m.scan_offset;
        if (toc.last.contains(m.track) && m.lba >= head_of(toc.tracks[m.track].end)) {
            m.track += svc::TrackCount{1};
            if (toc.last.contains(m.track)) {
                m.lba = head_of(toc.tracks[m.track].start);
            } else {
                m.lba = head_of(toc.end);
                m.cdda.locate();
                m.status = SegaCddStatus::End;
                m.is_data = true;
                return {};
            }
        } else if (toc.last.contains(m.track) && m.lba < head_of(toc.tracks[m.track].start)) {
            if (m.track != svc::TrackIndex{}) {
                m.track -= svc::TrackCount{1};
                m.lba = head_of(toc.tracks[m.track].end);
            } else {
                m.lba = HeadLba{};
            }
        }
        m.cdda.locate();
        m.is_data = toc.last.contains(m.track) && toc.tracks[m.track].type != TrackType::Cdda;
        return {};
    }

    stats_.idle_ticks.add();
    return {};
}

Ex<void> SegaCddEngine::send_sector_(CdDialectPorts& p) {

    auto& m = st_;
    const svc::disc::Toc& toc = p.geom.toc;
    const svc::disc::Track& tk = toc.tracks[m.track];
    const bool data_track = tk.type != TrackType::Cdda;

    pump_pipeline_(p.geom);

    if (p.egress_busy()) {
        stats_.busy_ticks.add();
        return {};
    }

    if (!can_send_ready_(tk.type, row_.ready_probe_skips_mode1, p.link)) {
        stats_.flow_waits.add();
        return {};
    }

    std::size_t len = svc::disc::kRawFrameBytes;
    IoIndex idx = io_.data;
    if (data_track) {

        const Msf msf = msf_of(m.lba + kPregapSectors);
        const std::span<std::uint8_t> header = std::span(sec_buf_).subspan(
            kDataHeaderAt,
            kDataHeaderBytes
        );
        header[0] = bcd(msf.m);
        header[1] = bcd(msf.s);
        header[2] = bcd(msf.f);
        header[3] = 0x01;
        if (const std::optional<Lba> at = m.lba.readable()) {

            const svc::disc::DiscTake got = facts_.disc.take(
                svc::disc::DiscAsk{.form = svc::disc::DiscForm::UserData, .lba = *at},
                std::as_writable_bytes(
                    std::span(sec_buf_).subspan(kUserDataAt, svc::disc::kUserDataBytes)
                )
            );
            if (!got.is_bytes()) {
                stats_.substitutes.add();
            }
            facts_.disc.hint(
                svc::disc::DiscAsk{
                    .form = svc::disc::DiscForm::UserData,
                    .lba = *(m.lba + SectorCount{1}).readable()
                }
            );
        }
    } else {
        if (m.lba >= head_of(tk.start)) {
            m.is_data = false;
        }

        const SectorCount sectors = m.cdda.frame_sectors();
        len = sectors.bytes(proto::BlockSize{svc::disc::kRawFrameBytes}).file_word<std::size_t>();
        idx = io_.cdda;
        if (!m.is_data) {
            const HeadLba from = m.cdda.at(m.lba);
            for (SectorCount i{}; i < sectors; i += SectorCount{1}) {
                const auto read_lba = (from + i).readable();
                if (read_lba) {
                    const svc::disc::DiscTake got = facts_.disc.take(
                        svc::disc::DiscAsk{.form = svc::disc::DiscForm::RawFrame, .lba = *read_lba},
                        std::as_writable_bytes(
                            infra::affine::from(
                                std::span<std::uint8_t>{sec_buf_},
                                i.bytes(proto::BlockSize{svc::disc::kRawFrameBytes})
                            )
                                .first(svc::disc::kRawFrameBytes)
                        )
                    );
                    if (!got.is_bytes()) {
                        stats_.substitutes.add();
                    }
                }
            }
            m.cdda.read(sectors);
        }
    }

    const std::span<const std::uint8_t> sub = subcode_stage_();
    const std::span<const std::uint8_t> sector = std::span<const std::uint8_t>(sec_buf_).first(len);
    if (p.link.egress_bound()) {
        if (auto r = p.link.submit_sector({io_.subcode, sub, idx, sector}); !r)
            return r;
    } else {
        if (!sub.empty()) {
            if (auto r = send_frame(p.link, io_.subcode, sub); !r)
                return r;
        }
        if (auto r = send_frame(p.link, idx, sector); !r)
            return r;
    }

    if (!data_track) {
        stats_.cdda_sectors.add(
            infra::Tally{static_cast<std::uint32_t>(len / svc::disc::kRawFrameBytes)}
        );
    } else {
        stats_.data_sectors.add();
    }

    m.lba += SectorCount{1};
    if (toc.last.contains(m.track) && m.lba >= head_of(toc.tracks[m.track].end)) {
        m.track += svc::TrackCount{1};
        m.is_data = true;
    }

    pump_pipeline_(p.geom);
    return {};
}

std::span<const std::uint8_t> SegaCddEngine::subcode_stage_() {

    auto& m = st_;
    const std::optional<Lba> sub_at = m.lba.readable();
    if (!sub_at)
        return {};
    const svc::disc::DiscTake sub_got = facts_.disc.take(
        svc::disc::DiscAsk{.form = svc::disc::DiscForm::Subcode, .lba = *sub_at},
        std::as_writable_bytes(std::span(sub_buf_).first(svc::disc::kSubcodeBytes))
    );
    facts_.disc.hint(
        svc::disc::DiscAsk{
            .form = svc::disc::DiscForm::Subcode,
            .lba = *(m.lba + SectorCount{1}).readable()
        }
    );
    if (!sub_got.is_bytes()) {
        stats_.subcode_substitutes.add();
        return {};
    }
    return std::span<const std::uint8_t>(sub_buf_).first(kSubcodeFrameBytes);
}

void SegaCddEngine::hint_at_(HeadLba lba, const svc::disc::DiscGeometry& geom) noexcept {
    const std::optional<Lba> at = lba.readable();
    if (!at)
        return;
    const svc::disc::Toc& toc = geom.toc;
    const svc::TrackIndex tr = track_scan(toc, lba);
    const bool data = toc.last.contains(tr) && toc.tracks[tr].type != TrackType::Cdda;

    prime_head(
        facts_.disc,
        *at,
        {.form = data ? svc::disc::DiscForm::UserData : svc::disc::DiscForm::RawFrame,
         .pair = !data,
         .subcode = true}
    );
}

void SegaCddEngine::pump_pipeline_(const svc::disc::DiscGeometry& geom) noexcept {
    auto& m = st_;
    const svc::disc::Toc& toc = geom.toc;
    const std::optional<Lba> head = m.lba.readable();
    if (toc.last == svc::TrackCount{} || !head)
        return;
    const svc::TrackIndex tr = track_scan(toc, m.lba);
    if (toc.last.contains(tr) && toc.tracks[tr].type != TrackType::Cdda) {
        facts_.disc.hint(svc::disc::DiscAsk{.form = svc::disc::DiscForm::UserData, .lba = *head});
    } else if (const std::optional<Lba> from = m.cdda.at(m.lba).readable()) {
        facts_.disc.hint(svc::disc::DiscAsk{.form = svc::disc::DiscForm::RawFrame, .lba = *from});
        if (const std::optional<Lba> next = m.cdda.at(m.lba + SectorCount{1}).readable()) {
            facts_.disc.hint(
                svc::disc::DiscAsk{.form = svc::disc::DiscForm::RawFrame, .lba = *next}
            );
        }
    }
    facts_.disc.hint(svc::disc::DiscAsk{.form = svc::disc::DiscForm::Subcode, .lba = *head});
}

void SegaCddEngine::seek_(HeadLba lba, bool play, const svc::disc::DiscGeometry& geom) {

    auto& m = st_;
    const svc::disc::Toc& toc = geom.toc;
    m.latency = (play ? kPlayBiasTicks : PollTicks{}) + seek_latency_ticks(lba - m.lba);
    m.lba = lba;
    m.track = track_scan(toc, lba);
    hint_at_(lba, geom);

    m.cdda.locate();
    if (play)
        m.cdda.reprime();
}

void SegaCddEngine::do_reset_machine() noexcept {

    auto& m = st_;
    m.latency = kLoadSettleTicks;
    m.track = svc::TrackIndex{};
    m.lba = HeadLba{};
    m.cdda.locate();
    m.cdda.reprime();
    m.scan_offset = SectorCount{};
    m.is_data = true;
    m.status = SegaCddStatus::Stop;
    m.stat = SegaCddStat{};
}

void SegaCddEngine::command_exec_(const Comm& frame, const svc::disc::DiscGeometry& geom) {

    auto& m = st_;
    const svc::disc::Toc& toc = geom.toc;
    using Field = SegaCddStat::Field;
    const auto cur_type_nib = [&]() -> std::uint8_t {
        return toc.last.contains(m.track) ? static_cast<std::uint8_t>(toc.tracks[m.track].type)
                                          : 0u;
    };
    const auto write_msf = [&](HeadLba lba) {
        m.stat.set_msf(msf_of(lba));
    };
    const auto write_absent_track = [&]() {
        m.stat.set(Field::Bcd0Tens, SegaCddStat::kAbsent);
        m.stat.set(Field::Bcd0Ones, SegaCddStat::kAbsent);
    };
    const auto write_track = [&]() {
        if (toc.last.contains(m.track)) {
            m.stat.set_bcd(SegaCddStat::BcdSlot::Bcd0, m.track.number());
        } else {
            write_absent_track();
        }
    };

    const std::optional<SegaCddCommand> command = frame.opcode();
    if (!command) {
        m.stat.set_status(m.status);
        return;
    }

    switch (*command) {
        case SegaCddCommand::Idle:

            if (m.latency <= kSubCommandGateTicks) {
                m.stat.set_status(m.status);
                if (m.stat.subcommand() == 0x0F) {
                    m.stat.set_subcommand(0x0);
                    write_msf(m.lba + kPregapSectors);
                    m.stat.set_type_byte(cur_type_nib() != 0 ? 0x04 : 0x00);
                } else if (m.stat.subcommand() == 0x00) {
                    write_msf(m.lba + kPregapSectors);
                    m.stat.set_type_byte(cur_type_nib() != 0 ? 0x04 : 0x00);
                } else if (m.stat.subcommand() == 0x01) {
                    const HeadLba base = toc.last.contains(m.track)
                        ? head_of(toc.tracks[m.track].start)
                        : HeadLba{};
                    write_msf(HeadLba{} + (m.lba - base).magnitude());
                    m.stat.set_type_byte(cur_type_nib() != 0 ? 0x04 : 0x00);
                } else if (m.stat.subcommand() == 0x02) {
                    write_track();
                }
            }
            break;

        case SegaCddCommand::Stop:
            m.status = SegaCddStatus::Stop;
            m.is_data = true;
            m.stat.set_status(m.status);
            m.stat.clear_from(Field::Subcommand);
            break;

        case SegaCddCommand::Toc: {
            if (m.status == SegaCddStatus::Stop)
                m.status = SegaCddStatus::Toc;
            switch (frame.toc_submode()) {
                case TocSubmode::Position:
                    m.stat.set_status(m.status);
                    m.stat.set_subcommand(0x0);
                    write_msf(m.lba + kPregapSectors);
                    m.stat.set_type_byte(static_cast<std::uint8_t>(cur_type_nib() << 2));
                    break;
                case TocSubmode::TrackRelative: {
                    const HeadLba base = toc.last.contains(m.track)
                        ? head_of(toc.tracks[m.track].start)
                        : HeadLba{};
                    m.stat.set_status(m.status);
                    m.stat.set_subcommand(0x1);
                    write_msf(HeadLba{} + (m.lba - base).magnitude());
                    m.stat.set_type_byte(static_cast<std::uint8_t>(cur_type_nib() << 2));
                    break;
                }
                case TocSubmode::TrackNumber:
                    m.stat.set_status(m.status);
                    m.stat.set_subcommand(0x2);
                    write_track();
                    m.stat.clear_from(Field::Bcd1Tens);
                    break;
                case TocSubmode::LeadOut:
                    m.stat.set_status(m.status);
                    m.stat.set_subcommand(0x3);
                    write_msf(head_of(toc.end) + kPregapSectors);
                    m.stat.set_type_byte(0);
                    break;
                case TocSubmode::FirstLast:
                    m.stat.set_status(m.status);
                    m.stat.set_subcommand(0x4);
                    m.stat.set(Field::Bcd0Tens, 0);
                    m.stat.set(Field::Bcd0Ones, 1);
                    m.stat.set_bcd(SegaCddStat::BcdSlot::Bcd1, toc.last);
                    m.stat.clear_from(Field::Bcd2Tens);
                    break;
                case TocSubmode::TrackInfo: {

                    const svc::TrackNumber track = toc.last.clamped_number(
                        svc::CueField{frame.digits(SegaCddStat::BcdSlot::Bcd1)}
                    );
                    const svc::disc::Track& tk = toc.tracks[track.index()];
                    const Msf msf = msf_of(head_of(tk.start) + kPregapSectors);
                    m.stat.set_status(m.status);
                    m.stat.set_subcommand(0x5);
                    m.stat.set_bcd(SegaCddStat::BcdSlot::Bcd0, msf.m);
                    m.stat.set_bcd(SegaCddStat::BcdSlot::Bcd1, msf.s);
                    const std::uint8_t f_packed = cdwire::bcd(msf.f);
                    m.stat.set(
                        Field::Bcd2Tens,
                        static_cast<std::uint8_t>(
                            (f_packed >> 4) | (static_cast<std::uint8_t>(tk.type) << 3)
                        )
                    );
                    m.stat.set(
                        Field::Bcd2Ones,
                        static_cast<std::uint8_t>(f_packed & SegaCddStat::kNibbleMask)
                    );
                    m.stat.set(
                        Field::Type,
                        static_cast<std::uint8_t>(cdwire::bcd(track) & SegaCddStat::kNibbleMask)
                    );
                    break;
                }
                case TocSubmode::SubQ:
                    m.stat.set_status(m.status);
                    m.stat.set_subcommand(0x6);
                    m.stat.clear_from(Field::Bcd0Tens);
                    break;
            }
            break;
        }

        case SegaCddCommand::Play:
        case SegaCddCommand::Seek: {

            const Msf msf = frame.msf();
            const HeadLba lba = HeadLba::of(msf) - kPregapSectors;
            const bool play = *command == SegaCddCommand::Play;
            seek_(lba, play, geom);
            m.is_data = true;
            m.status = play ? SegaCddStatus::Play : SegaCddStatus::Seek;
            m.stat.set_status(SegaCddStatus::Seek);
            m.stat.set_subcommand(0xF);
            m.stat.clear_from(Field::Bcd0Tens);
            break;
        }

        case SegaCddCommand::Pause:
            m.is_data = true;
            m.status = SegaCddStatus::Pause;
            m.stat.set_status(m.status);
            break;

        case SegaCddCommand::Resume:
            m.status = SegaCddStatus::Play;
            m.stat.set_status(m.status);
            m.cdda.reprime();
            break;

        case SegaCddCommand::FwScan:
            m.scan_offset = SectorCount{kCdScanSpeed};
            m.status = SegaCddStatus::Scan;
            m.stat.set_status(m.status);
            break;

        case SegaCddCommand::RwScan:
            m.scan_offset = SectorCount{-kCdScanSpeed};
            m.status = SegaCddStatus::Scan;
            m.stat.set_status(m.status);
            break;

        case SegaCddCommand::TrackMove:

            m.is_data = true;
            m.status = SegaCddStatus::Pause;
            m.stat.set_status(m.status);
            break;

        case SegaCddCommand::TrackPlay: {

            const svc::TrackIndex
                row = toc.last
                          .clamped_number(svc::CueField{frame.digits(SegaCddStat::BcdSlot::Bcd0)})
                          .index();
            const HeadLba lba = head_of(toc.tracks[row].start);
            seek_(lba, true, geom);
            m.is_data = true;
            m.status = SegaCddStatus::Play;
            m.stat.set_status(SegaCddStatus::Seek);
            m.stat.set_subcommand(0xF);
            m.stat.clear_from(Field::Bcd0Tens);
            break;
        }

        case SegaCddCommand::TrayClose:
            m.is_data = true;
            m.status = m.loaded ? SegaCddStatus::Toc : SegaCddStatus::NoDisc;
            m.stat.set_status(SegaCddStatus::Stop);
            break;

        case SegaCddCommand::TrayOpen:
            m.is_data = true;
            m.status = SegaCddStatus::Open;
            m.stat.set_status(SegaCddStatus::Open);
            break;
    }
}

}
