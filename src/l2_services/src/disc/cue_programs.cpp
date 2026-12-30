// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "disc_lex.h"
#include "infra/affine.h"
#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "infra/endian.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/disc/file_chain_cue_program.h"
#include "svc/disc/index_pair_cue_program.h"
#include "svc/disc/index_triple_cue_program.h"
#include "svc/disc/sentinel_cue_program.h"

namespace mister::svc::disc {

using namespace disc::detail;

namespace {

constexpr std::string_view kMode1Cooked = "MODE1/2048";
constexpr std::string_view kMode1Raw = "MODE1/2352";
constexpr std::string_view kMode2Raw = "MODE2/2352";

constexpr OpenFileId kNoBacking{kMaxTracks};

constexpr std::string_view kSegaMagic = "SEGADISCSYSTEM";

struct ChainTrackType {
    std::string_view token;
    TrackType type;
    std::uint32_t sector_size;
};

constexpr std::array<ChainTrackType, 5> kChainTrackTypes{{
    {"AUDIO", TrackType::Cdda, kRawFrameBytes},
    {kMode1Raw, TrackType::Mode1, kRawFrameBytes},
    {kMode1Cooked, TrackType::Mode1, kUserDataBytes},
    {kMode2Raw, TrackType::Mode2, kRawFrameBytes},
    {"MODE2/2336", TrackType::Mode2, kMode2Cooked},
}};

constexpr proto::BlockSize kCookedSector{kUserDataBytes};
constexpr proto::BlockSize kRawSector{kRawFrameBytes};

constexpr auto position_bytes = [](Lba pos, proto::BlockSize unit) noexcept {
    return unit.position_of(pos).seek_offset();
};

struct WaveSamples {
    FileSize header{};
    FileSize end{};
    bool cd_audio = false;
};

[[nodiscard]] bool names_cd_audio(std::span<const std::byte, 16> fmt) {
    constexpr std::uint16_t kPcm = 1;
    constexpr std::uint16_t kExtensible = 0xFFFE;
    constexpr std::uint16_t kStereo = 2;
    constexpr std::uint32_t kCdRate = 44'100;
    constexpr std::uint16_t kSampleBits = 16;
    const auto format = infra::load_le<std::uint16_t>(fmt.subspan<0, 2>());
    return (format == kPcm || format == kExtensible)
        && infra::load_le<std::uint16_t>(fmt.subspan<2, 2>()) == kStereo
        && infra::load_le<std::uint32_t>(fmt.subspan<4, 4>()) == kCdRate
        && infra::load_le<std::uint16_t>(fmt.subspan<14, 2>()) == kSampleBits;
}

std::optional<WaveSamples> find_wave_samples(IFile& file, FileSize size) {
    constexpr std::size_t kTagBytes = 4;
    using Tag = std::span<const std::byte, kTagBytes>;
    const auto is = [](Tag at, std::string_view tag) {
        return std::memcmp(at.data(), tag.data(), kTagBytes) == 0;
    };

    std::array<std::byte, 3 * kTagBytes> riff{};
    if (!file.read_exact_at(proto::kFileStart, riff))
        return std::nullopt;
    const std::span<const std::byte, 3 * kTagBytes> head{riff};
    if (!is(head.first<kTagBytes>(), "RIFF") || !is(head.last<kTagBytes>(), "WAVE"))
        return std::nullopt;
    proto::FileOffset at = proto::kFileStart + FileSize{riff.size()};
    constexpr int kMostChunks = 16;
    constexpr infra::ByteCount kChunkAlign{2};
    std::array<std::byte, 4 * kTagBytes> fmt{};
    bool cd_audio = false;
    for (int i = 0; i < kMostChunks; ++i) {
        std::array<std::byte, 2 * kTagBytes> raw{};
        if (!file.read_exact_at(at, raw))
            return std::nullopt;
        const std::span<const std::byte, 2 * kTagBytes> chunk{raw};
        at += FileSize{raw.size()};
        const FileSize body{infra::load_le<std::uint32_t>(chunk.last<kTagBytes>())};
        if (is(chunk.first<kTagBytes>(), "data")) {
            const FileSize header = at - proto::kFileStart;
            return WaveSamples{
                .header = header,
                .end = header.advance(body).min(size),
                .cd_audio = cd_audio
            };
        }
        if (is(chunk.first<kTagBytes>(), "fmt ")) {
            cd_audio = body >= FileSize{fmt.size()}
                && file.read_exact_at(at, fmt).has_value()
                && names_cd_audio(fmt);
        }
        at += body;
        if (body.misaligned_to(kChunkAlign))
            at += FileSize{1};
    }
    return std::nullopt;
}

struct ChainFile {
    enum class Samples : std::uint8_t { LittleEndian, BigEndian, Wave };
    std::string_view name;
    Samples samples = Samples::LittleEndian;
};

[[nodiscard]] std::optional<ChainFile> binary_file_of(std::string_view line) {
    const std::size_t opening = line.find('"');
    const std::size_t closing = opening == std::string_view::npos ? opening
                                                                  : line.find('"', opening + 1);
    if (closing == std::string_view::npos
        || closing == opening + 1
        || !infra::icontains(line.substr(closing + 1), "BINARY")) {
        return std::nullopt;
    }
    return ChainFile{.name = line.substr(opening + 1, closing - opening - 1)};
}

[[nodiscard]] std::optional<ChainFile> audio_file_of(std::string_view line) {
    constexpr auto kCompressed = std::to_array<std::string_view>(
        {"MP3", "AIFF", "FLAC", "OGG", "OPUS", "APE", "WV"}
    );
    const CueFileDecl decl = take_cue_file(lstrip(past(line, kKwFile)));
    if (decl.name.empty())
        return std::nullopt;
    const std::string_view format = infra::trim_start_matches(decl.format, "\" \t");
    const std::string_view ext = infra::extension_any_sep(decl.name);
    for (const std::string_view kind : kCompressed) {
        if (infra::istarts_with(format, kind))
            return std::nullopt;
        if (!ext.empty() && infra::ieq(ext.substr(1), kind))
            return std::nullopt;
    }
    ChainFile file{.name = decl.name};
    if (infra::istarts_with(format, "MOTOROLA"))
        file.samples = ChainFile::Samples::BigEndian;
    if (infra::istarts_with(format, "WAVE"))
        file.samples = ChainFile::Samples::Wave;
    return file;
}

}

Ex<void> SentinelCueProgram::parse(std::string_view cue_path, const CueMount& m) const {

    m.cdda_order = CddaOrder::LittleEndian;

    auto text_r = m.io.read_cue_text(cue_path);
    if (!text_r)
        return std::unexpected(text_r.error());
    const std::string text = std::move(*text_r);

    const std::string_view base_dir = infra::dir_prefix_any_sep(cue_path);

    TrackCount last{};
    BlockCount pregap{};

    BlockCount track_pregap{};
    FileSize hdr{};
    std::string fname;
    PendingFile pending;
    OpenFileId last_backing{};
    bool track0_size_stated = false;
    bool aborted = false;

    proto::BlockSize running_ss{};
    const bool pregap_relative = policy_.program == CuePolicy::Program::SentinelPregapRelative;

    LineReader reader(text);
    char line[1024];
    while (reader.next(std::span(line))) {
        std::string_view sv = lstrip(std::string_view(line));

        if (sv.starts_with("FILE")) {
            const CueFileDecl decl = take_cue_file(lstrip(past(sv, kKwFile)));
            const std::string_view rest = decl.format;

            fname.assign(base_dir);
            fname.append(decl.name);

            auto f = m.io.open_file(fname);
            if (!f)
                return std::unexpected(f.error());
            auto sz = (*f)->size();
            if (!sz)
                return std::unexpected(sz.error());

            if (rest.find("BINARY") == std::string_view::npos
                && rest.find("MOTOROLA") == std::string_view::npos
                && rest.find("WAVE") == std::string_view::npos) {
                return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
            }

            constexpr FileSize kWavHeaderBytes{44};
            const bool wav_header = policy_.wav_header_skip && infra::iends_with(fname, ".wav");
            hdr = wav_header ? kWavHeaderBytes : FileSize{};
            FileSize end = *sz;
            if (policy_.wave_data_chunk) {
                if (const std::optional<WaveSamples> pass = find_wave_samples(**f, *sz)) {
                    hdr = pass->header;
                    end = pass->end;
                }
            }
            pending.adopt(std::move(*f), end);
            pregap = BlockCount{};

            track_pregap = BlockCount{};
            m.toc.tracks[last.next_index()].offset = 0;
            continue;
        }

        if (sv.starts_with("TRACK")) {
            std::string_view rest = past(sv, kKwTrack);
            const auto number = take_uint(rest, kCueFieldDigits);
            if (!number)
                continue;

            if (!last.next_index().number().matches(CueField{*number})) {
                aborted = true;
                break;
            }

            track_pregap = BlockCount{};
            Track& t = m.toc.tracks[last.next_index()];

            switch (policy_.type_detect) {
                case CuePolicy::TypeDetect::Track0Only:

                    if (last.empty()) {
                        if (sv.find(kMode1Cooked) != std::string_view::npos) {
                            t.sector_size = kUserDataBytes;
                            t.type = TrackType::Mode1;
                            track0_size_stated = true;
                        } else if (sv.find(kMode1Raw) != std::string_view::npos) {
                            t.sector_size = kRawFrameBytes;
                            t.type = TrackType::Mode1;
                            track0_size_stated = true;
                        }
                    }
                    break;
                case CuePolicy::TypeDetect::PerTrackRunningSize:

                    if (sv.find(kMode1Cooked) != std::string_view::npos) {
                        running_ss = kCookedSector;
                        t.type = TrackType::Mode1;
                    } else if (sv.find(kMode1Raw) != std::string_view::npos) {
                        running_ss = kRawSector;
                        t.type = TrackType::Mode1;
                    } else if (sv.find(kMode2Raw) != std::string_view::npos) {
                        running_ss = kRawSector;
                        t.type = TrackType::Mode2;
                    }
                    if (t.type != TrackType::Cdda)
                        t.sector_size = running_ss.block_bytes();
                    break;
                case CuePolicy::TypeDetect::PerTrack:

                    if (sv.find(kMode1Cooked) != std::string_view::npos) {
                        t.sector_size = kUserDataBytes;
                        t.type = TrackType::Mode1;
                        if (last.empty())
                            track0_size_stated = true;
                    } else if (sv.find(kMode1Raw) != std::string_view::npos) {
                        t.sector_size = kRawFrameBytes;
                        t.type = TrackType::Mode1;
                        if (last.empty())
                            track0_size_stated = true;
                    } else if (sv.find("AUDIO") != std::string_view::npos) {
                        t.sector_size = kRawFrameBytes;
                        t.type = TrackType::Cdda;
                    }
                    break;
            }

            if (!last.empty() && !pending.is_open())
                m.toc.tracks[last.last_index()].end = Lba{0};
            continue;
        }

        if (sv.starts_with("PREGAP")) {
            if (const auto frames = take_msf(past(sv, kKwPregap))) {
                pregap += *frames;
                track_pregap = *frames;
            }
            continue;
        }

        if (sv.starts_with("INDEX")) {
            std::string_view rest = past(sv, kKwIndex);
            const auto index = take_uint(rest, kCueFieldDigits);
            if (!index)
                continue;
            const auto frames = take_msf(rest);
            if (!frames)
                continue;

            if (*index == 0) {

                if (!last.empty() && m.toc.tracks[last.last_index()].end == Lba{0}) {
                    m.toc.tracks[last.last_index()].end = pregap_relative
                        ? Lba{0} + pregap
                        : Lba{0} + (*frames + pregap);
                }
                continue;
            }
            if (*index != 1)
                continue;

            Track& t = m.toc.tracks[last.next_index()];
            t.number = last.next_index().number();
            const std::int64_t header_bytes = static_cast<std::int64_t>(hdr.v);

            const bool accumulate = (policy_.offset_op == CuePolicy::OffsetOp::Accumulate);
            if (accumulate) {
                t.offset += position_bytes(Lba{0} + pregap, kRawSector);
            }

            if (!pending.is_open()) {

                if (m.table.count().empty()) {
                    return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
                }
                t.backing = last_backing;
                t.start = Lba{0} + (*frames + pregap);
                if (!accumulate) {
                    t.offset = position_bytes(Lba{0} + pregap, proto::BlockSize{t.sector_size})
                        - header_bytes;
                }
                if (!last.empty() && m.toc.tracks[last.last_index()].end == Lba{0}) {
                    m.toc.tracks[last.last_index()].end = pregap_relative ? t.start - track_pregap
                                                                          : t.start;
                }
            } else {

                const auto pushed = m.table.push(pending.take());
                if (!pushed)
                    return std::unexpected(pushed.error());
                last_backing = *pushed;
                t.backing = last_backing;

                t.start = m.toc.end + pregap;

                proto::BlockSize ss{t.sector_size};
                switch (policy_.type_detect) {
                    case CuePolicy::TypeDetect::Track0Only:

                        ss = (t.type != TrackType::Cdda)
                            ? proto::BlockSize{m.toc.tracks[TrackIndex{}].sector_size}
                            : kRawSector;
                        break;
                    case CuePolicy::TypeDetect::PerTrack:
                    case CuePolicy::TypeDetect::PerTrackRunningSize:

                        break;
                }
                if (ss.empty())
                    ss = kRawSector;

                if (accumulate) {
                    t.offset += position_bytes(m.toc.end, kRawSector);
                } else {
                    t.offset = position_bytes(t.start, ss) - header_bytes;
                }

                const FileSize payload = pending.size.after_header(hdr);
                t.end = t.start + ss.blocks_covering(payload);
                if (pregap_relative) {
                    t.file_index1 = *frames;
                } else {
                    t.start += *frames;
                }
                m.toc.end = t.end;
            }

            last += TrackCount{1};
            if (last == kMaxCueTracks)
                break;
            continue;
        }
    }

    if (aborted) {
        return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
    }

    if (!last.empty() && m.toc.tracks[last.last_index()].end == Lba{0}) {
        m.toc.end += pregap;
        m.toc.tracks[last.last_index()].end = m.toc.end;
    }
    if (last.empty()) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    switch (policy_.type_detect) {
        case CuePolicy::TypeDetect::PerTrackRunningSize:

            m.toc.sector_size = (running_ss.empty() ? kRawSector : running_ss).block_bytes();
            break;
        case CuePolicy::TypeDetect::Track0Only:
        case CuePolicy::TypeDetect::PerTrack:

            if (track0_size_stated) {
                m.toc.sector_size = m.toc.tracks[TrackIndex{}].sector_size;
            } else if (
                policy_.sniff_sega_disc_system && m.table.holds(m.toc.tracks[TrackIndex{}].backing)
            ) {
                std::byte head[16]{};
                IFile* f = m.table.file(m.toc.tracks[TrackIndex{}].backing);
                m.toc.sector_size = kRawFrameBytes;
                if (f != nullptr) {
                    auto rd = f->read_at(
                        proto::kFileStart,
                        std::span<std::byte>(head, sizeof(head))
                    );
                    if (rd
                        && *rd == infra::ByteCount{sizeof(head)}
                        && std::memcmp(head, kSegaMagic.data(), kSegaMagic.size()) == 0) {
                        m.toc.sector_size = kUserDataBytes;
                    }
                }
            } else {
                m.toc.sector_size = kRawFrameBytes;
            }
            break;
    }

    switch (policy_.type_detect) {
        case CuePolicy::TypeDetect::Track0Only:
        case CuePolicy::TypeDetect::PerTrackRunningSize:
            last.for_each_index([&](TrackIndex i) {
                Track& row = m.toc.tracks[i];
                if (row.type != TrackType::Cdda)
                    row.sector_size = m.toc.sector_size;
            });
            break;
        case CuePolicy::TypeDetect::PerTrack:

            break;
    }

    m.toc.close(last);

    std::string sub_name;
    if (policy_.sub_naming == CuePolicy::SubNaming::LastTrackFilename
        && fname.size() > kExtSub.size()) {
        sub_name.assign(fname, 0, fname.size() - kExtSub.size());
    }
    if (!sub_name.empty()) {
        sub_name.append(".sub");
        auto s = m.io.open_file(sub_name);
        if (s) {
            m.subcode.attach(std::move(*s));
            m.toc.has_subcode = true;
        }
    }
    return {};
}

Ex<void> IndexTripleCueProgram::parse(std::string_view cue_path, const CueMount& m) const {
    m.cdda_order = CddaOrder::LittleEndian;

    auto text_r = m.io.read_cue_text(cue_path);
    if (!text_r)
        return std::unexpected(text_r.error());
    const std::string text = std::move(*text_r);

    const std::string_view base_dir = infra::dir_prefix_any_sep(cue_path);

    TrackCount last{};

    BlockCount pregap{};
    std::string fname;
    PendingFile pending;

    LineReader reader(text);
    char line[1024];
    while (reader.next(std::span(line))) {
        std::string_view sv = lstrip(std::string_view(line));

        if (sv.starts_with("FILE")) {
            const CueFileDecl decl = take_cue_file(lstrip(past(sv, kKwFile)));
            const std::string_view rest = decl.format;
            fname.assign(base_dir);
            fname.append(decl.name);

            auto f = m.io.open_file(fname);
            if (!f)
                return std::unexpected(f.error());
            auto sz = (*f)->size();
            if (!sz)
                return std::unexpected(sz.error());

            if (rest.find("BINARY") == std::string_view::npos) {
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            pending.adopt(std::move(*f), *sz);
            continue;
        }

        if (sv.starts_with("TRACK")) {
            std::string_view rest = past(sv, kKwTrack);
            const auto number = take_uint(rest, kCueFieldDigits);
            if (!number)
                continue;
            pregap = BlockCount{};

            if (!last.next_index().number().matches(CueField{*number})) {
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            Track& t = m.toc.tracks[last.next_index()];
            if (sv.find(kMode1Raw) != std::string_view::npos
                || sv.find(kMode2Raw) != std::string_view::npos) {
                t.sector_size = kRawFrameBytes;
                t.type = TrackType::Mode1;

                if (last.empty())
                    m.toc.end = Lba{0} + kRedBookPregap;
            } else if (sv.find("AUDIO") != std::string_view::npos) {
                t.sector_size = kRawFrameBytes;
                t.type = TrackType::Cdda;
            } else {

                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            continue;
        }

        if (sv.starts_with("PREGAP")) {
            if (const auto frames = take_msf(past(sv, kKwPregap))) {
                pregap += *frames;
                m.toc.tracks[last.next_index()].pregap_declared = true;
            }
            continue;
        }

        if (sv.starts_with("INDEX")) {
            std::string_view rest = past(sv, kKwIndex);
            const auto index = take_uint(rest, kCueFieldDigits);
            if (!index)
                continue;
            const auto frames = take_msf(rest);
            if (!frames)
                continue;

            if (*index == 0) {

                if (!pending.is_open())
                    pregap = *frames;
                continue;
            }
            if (*index != 1)
                continue;

            Track& t = m.toc.tracks[last.next_index()];
            t.number = last.next_index().number();

            if (!pending.is_open()) {

                if (m.table.count().empty()) {
                    return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
                }
                t.backing = m.toc.tracks[TrackIndex{}].backing;
                Lba start = Lba{0} + *frames;
                if (t.pregap_declared)
                    start += pregap;

                const std::int64_t start_bytes = position_bytes(
                    start,
                    proto::BlockSize{t.sector_size}
                );
                std::int64_t file_base = start_bytes;
                if (!last.empty()) {

                    m.toc.tracks[last.last_index()].end = start;
                    if (pregap != BlockCount{}) {

                        if (!t.pregap_declared && pregap > *frames) {
                            return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
                        }
                        t.pregap = start - pregap - Lba{0};
                        if (!t.pregap_declared) {
                            file_base -= position_bytes(Lba{0} + t.pregap, kRawSector);
                        } else {
                            t.pregap = pregap;
                        }
                    }
                } else if (t.type != TrackType::Cdda) {
                    t.pregap = kRedBookPregap;
                }
                t.start = start;
                t.offset = start_bytes - file_base;
            } else {

                const auto pushed = m.table.push(pending.take());
                if (!pushed)
                    return std::unexpected(pushed.error());
                t.backing = *pushed;

                t.pregap = *frames;
                if (t.type != TrackType::Cdda && last.empty()) {
                    t.pregap = kRedBookPregap;
                }
                t.start = m.toc.end;
                const proto::BlockSize track_ss{t.sector_size};
                m.toc.end += track_ss.blocks_in(pending.size);
                t.offset = position_bytes(t.start, track_ss);
            }

            t.end = m.toc.end;
            last += TrackCount{1};
            if (last >= kMaxCueTracks)
                break;
            continue;
        }
    }

    if (last.empty()) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    m.toc.sector_size = m.toc.tracks[TrackIndex{}].sector_size;

    m.toc.close(last);
    return {};
}

constexpr std::int64_t kPregapShift{kRedBookPregap.v};

void IndexTripleCueProgram::shift_chd_toc_(Toc& toc, TrackCount count) const {
    count.for_each_index([&](TrackIndex i) {
        Track& t = toc.tracks[i];
        if (i == TrackIndex{}) {

            t.pregap = kRedBookPregap;
            t.start = Lba{0} + kRedBookPregap;
            t.end += kRedBookPregap;
        } else {

            const BlockCount frame_cnt = (t.end - t.start) + t.pregap;
            t.start = toc.tracks[i - TrackCount{1}].end;
            t.end = t.start + frame_cnt;
        }
        t.offset -= kPregapShift;
    });

    toc.end = toc.tracks[count.last_index()].end;
}

Ex<void> IndexPairCueProgram::parse(std::string_view cue_path, const CueMount& m) const {
    m.cdda_order = CddaOrder::LittleEndian;

    auto text_r = m.io.read_cue_text(cue_path);
    if (!text_r)
        return std::unexpected(text_r.error());
    const std::string text = std::move(*text_r);
    const std::string_view base_dir = infra::dir_prefix_any_sep(cue_path);

    TrackCount last{};
    BlockCount index0{};
    BlockCount index1{};
    Lba disc_end{};
    std::string fname;
    PendingFile pending;

    LineReader reader(text);
    char line[1024];
    while (reader.next(std::span(line))) {
        std::string_view sv = lstrip(std::string_view(line));

        if (sv.starts_with("FILE")) {
            const CueFileDecl decl = take_cue_file(lstrip(past(sv, kKwFile)));
            const std::string_view rest = decl.format;
            fname.assign(base_dir);
            fname.append(decl.name);
            auto f = m.io.open_file(fname);
            if (!f)
                return std::unexpected(f.error());
            auto sz = (*f)->size();
            if (!sz)
                return std::unexpected(sz.error());
            if (rest.find("BINARY") == std::string_view::npos) {
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            pending.adopt(std::move(*f), *sz);
            continue;
        }

        if (sv.starts_with("TRACK")) {
            std::string_view rest = past(sv, kKwTrack);
            const auto number = take_uint(rest, kCueFieldDigits);
            if (!number)
                continue;
            index0 = BlockCount{};
            if (!last.next_index().number().matches(CueField{*number})) {
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            Track& t = m.toc.tracks[last.next_index()];
            t.sector_size = kRawFrameBytes;
            if (last.empty())
                disc_end = Lba{} + kRedBookPregap;
            if (sv.find(kMode1Raw) != std::string_view::npos) {
                t.type = TrackType::Mode1;
            } else if (
                sv.find(kMode2Raw) != std::string_view::npos
                || sv.find("CDI/2352") != std::string_view::npos
            ) {
                t.type = TrackType::Mode2;
            } else if (sv.find("AUDIO") != std::string_view::npos) {
                t.type = TrackType::Cdda;
            } else {
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            continue;
        }

        if (sv.starts_with("INDEX")) {
            std::string_view rest = past(sv, kKwIndex);
            const auto index = take_uint(rest, kCueFieldDigits);
            if (!index)
                continue;
            const auto frames = take_msf(rest);
            if (!frames)
                continue;
            if (*index == 0) {
                index0 = *frames;
                continue;
            }
            if (*index != 1)
                continue;
            index1 = *frames;

            Track& t = m.toc.tracks[last.next_index()];
            t.number = last.next_index().number();
            const bool shared_file = !pending.is_open();
            if (shared_file) {

                if (last.empty())
                    return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
                if (index0 == BlockCount{})
                    index0 = index1;
            }

            if (index0 > index1) {
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            const BlockCount pregap = index1 - index0;
            Lba start{};
            std::int64_t file_offset = 0;
            if (shared_file) {
                start = Lba{0} + kRedBookPregap + index1;

                t.backing = (index0 != BlockCount{}) ? m.toc.tracks[TrackIndex{}].backing
                                                     : kNoBacking;
                file_offset = position_bytes(Lba{0} + index0, kRawSector);

                m.toc.tracks[last.last_index()].end = start - pregap;
            } else {

                const auto pushed = m.table.push(pending.take());
                if (!pushed)
                    return std::unexpected(pushed.error());
                t.backing = *pushed;
                start = disc_end + index0 + index1;
                disc_end += kRawSector.blocks_in(pending.size);
            }
            t.start = start;
            t.pregap = pregap;

            t.offset = position_bytes(start - pregap, kRawSector) - file_offset;
            t.end = disc_end;
            last += TrackCount{1};
            if (last >= kMaxCueTracks)
                break;
            continue;
        }
    }

    if (last.empty())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});

    m.toc.end = disc_end;
    m.toc.sector_size = kRawFrameBytes;

    m.toc.close(last);
    return {};
}

void IndexPairCueProgram::shift_chd_toc_(Toc& toc, TrackCount count) const {
    count.for_each_index([&](TrackIndex i) {
        Track& t = toc.tracks[i];
        t.start += kRedBookPregap;
        t.end += kRedBookPregap;
        t.offset -= kPregapShift;
    });
    toc.end += kRedBookPregap;
}

bool IndexPairCueProgram::pregap_in_own_file_() const {
    return true;
}

Ex<void> FileChainCueProgram::parse(std::string_view cue_path, const CueMount& m) const {
    m.cdda_order = CddaOrder::LittleEndian;

    auto text_r = m.io.read_cue_text(cue_path);
    if (!text_r)
        return std::unexpected(text_r.error());
    const std::string text = std::move(*text_r);
    const std::string_view base_dir = infra::dir_prefix_any_sep(cue_path);

    TrackCount last{};
    BlockCount synth{};
    BlockCount pending{};
    Lba file_base{};
    std::optional<ChainTrackType> type;
    std::optional<BlockCount> index0;
    std::string fname;
    std::string first_fname;
    ChainFile::Samples samples = ChainFile::Samples::LittleEndian;
    std::optional<OpenFileId> backing;
    FileSize fsize{};
    FileSize header{};

    std::optional<BlockCount> open_index1;

    const auto close_open = [&](BlockCount bound) noexcept {
        Track& p = m.toc.tracks[last.last_index()];
        p.end = p.start + infra::affine::saturating_sub(bound, *open_index1);
    };
    const auto file_frames = [&]() noexcept {
        return proto::BlockSize{m.toc.tracks[last.last_index()].sector_size}.blocks_in(fsize);
    };

    std::string_view remaining(text);
    while (!remaining.empty()) {

        const std::size_t eol = remaining.find_first_of("\r\n");
        const std::string_view sv = lstrip(remaining.substr(0, eol));
        remaining.remove_prefix(eol == std::string_view::npos ? remaining.size() : eol + 1);

        if (infra::istarts_with(sv, kKwFile)) {
            if (open_index1) {
                close_open(file_frames());
                file_base = m.toc.tracks[last.last_index()].end - synth;
            }
            const std::optional<ChainFile> file = policy_.chain_audio_files ? audio_file_of(sv)
                                                                            : binary_file_of(sv);
            if (!file)
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            fname.assign(base_dir);
            fname.append(file->name);
            samples = file->samples;
            if (first_fname.empty())
                first_fname = fname;
            backing.reset();
            open_index1.reset();
            continue;
        }

        if (infra::istarts_with(sv, kKwTrack)) {
            if (last == kMaxCueTracks)
                break;
            index0.reset();
            if (policy_.chain_audio_files) {
                std::string_view rest = past(sv, kKwTrack);
                const auto number = take_uint(rest);
                if (!number || !last.next_index().number().matches(CueField{*number}))
                    return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            const auto found = std::ranges::find_if(kChainTrackTypes, [&](const ChainTrackType& t) {
                return infra::icontains(sv, t.token);
            });
            if (found == kChainTrackTypes.end()) {
                return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
            }
            type = *found;
            continue;
        }

        if (infra::istarts_with(sv, kKwPregap)) {
            if (const auto frames = take_msf(past(sv, kKwPregap)))
                pending += *frames;
            continue;
        }

        if (infra::istarts_with(sv, kKwIndex) && type) {
            std::string_view rest = past(sv, kKwIndex);

            const std::uint32_t index = take_uint(rest).value_or(0);
            const BlockCount frames = take_msf(rest).value_or(BlockCount{});
            if (index == 0) {
                index0 = frames;
                continue;
            }
            if (index != 1)
                continue;
            if (last == kMaxCueTracks)
                break;

            if (!backing) {
                if (fname.empty()) {
                    return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
                }
                auto f = m.io.open_file(fname);
                if (!f)
                    return std::unexpected(f.error());
                auto sz = (*f)->size();
                if (!sz)
                    return std::unexpected(sz.error());
                header = FileSize{};
                fsize = *sz;
                if (samples == ChainFile::Samples::Wave) {
                    const std::optional<WaveSamples> pass = find_wave_samples(**f, *sz);
                    if (!pass || !pass->cd_audio)
                        return std::unexpected(last.refusal(Errc::bad_format, ERR_SITE()));
                    header = pass->header;
                    fsize = pass->end.after_header(pass->header);
                }
                const auto pushed = m.table.push(std::move(*f));
                if (!pushed)
                    return std::unexpected(pushed.error());
                backing = *pushed;
            }

            if (open_index1)
                close_open(index0.value_or(frames));

            synth += pending;
            const Lba base = file_base + synth;
            Track& t = m.toc.tracks[last.next_index()];
            t.number = last.next_index().number();
            t.type = type->type;
            t.sector_size = type->sector_size;
            t.backing = *backing;
            t.start = base + frames;

            t.offset = position_bytes(base, proto::BlockSize{t.sector_size})
                - (proto::kFileStart + header).seek_offset();
            t.big_endian = samples == ChainFile::Samples::BigEndian;
            t.pregap_in_file = infra::affine::saturating_sub(frames, index0.value_or(frames));
            t.pregap = t.pregap_in_file + pending;
            pending = BlockCount{};
            open_index1 = frames;
            last += TrackCount{1};
        }
    }

    if (open_index1)
        close_open(file_frames());
    if (last.empty())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});

    m.toc.end = m.toc.tracks[last.last_index()].end;
    m.toc.sector_size = m.toc.tracks[TrackIndex{}].sector_size;
    m.toc.close(last);

    if (policy_.sub_naming == CuePolicy::SubNaming::ImageOrFirstFile) {
        m.toc.has_subcode = m.subcode.open_beside(cue_path, m.io)
            || m.subcode.open_beside(first_fname, m.io);
    }
    return {};
}

bool FileChainCueProgram::pregap_in_own_file_() const {
    return policy_.chain_audio_files;
}

}
