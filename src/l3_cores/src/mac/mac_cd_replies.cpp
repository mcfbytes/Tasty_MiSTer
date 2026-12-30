// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/mac_cd_replies.h"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

#include "infra/byte_view.h"
#include "infra/endian.h"
#include "proto/types.h"
#include "svc/disc/track.h"
#include "svc/msf.h"
#include "svc/types.h"

namespace mister::cores::mac {

namespace {

constexpr std::byte kZero{};
constexpr std::byte kOne{1};

template <std::size_t N>
[[nodiscard]] consteval std::array<std::byte, N> bytes(const std::uint8_t (&raw)[N]) {
    std::array<std::byte, N> out{};
    std::ranges::transform(raw, out.begin(), [](std::uint8_t b) { return std::byte{b}; });
    return out;
}

class ReplyWriter {
public:
    void put(std::span<const std::byte> part) noexcept {
        const std::size_t n = std::min(part.size(), reply_.size() - at_);
        std::ranges::copy(part.first(n), reply_.begin() + static_cast<std::ptrdiff_t>(at_));
        at_ += n;
    }

    void close_length() noexcept {
        constexpr std::size_t kLength = sizeof(std::uint16_t);
        infra::store_be<std::uint16_t>(
            std::span(reply_).first<kLength>(),
            static_cast<std::uint16_t>(at_ - kLength)
        );
    }

    [[nodiscard]] const MacCdReply& reply() const noexcept { return reply_; }

private:
    MacCdReply reply_{};
    std::size_t at_ = 0;
};

[[nodiscard]] constexpr svc::Msf packed(svc::Msf at) noexcept {
    using Bcd = proto::PackedBcd;
    return svc::Msf{Bcd::unmasked_byte(at.m), Bcd::unmasked_byte(at.s), Bcd::unmasked_byte(at.f)};
}

[[nodiscard]] std::byte binary(svc::TrackNumber number) noexcept {
    std::array<std::byte, 1> out{};
    number.store_byte(out);
    return out.front();
}

[[nodiscard]] constexpr svc::Msf from_pregap(CdAddress at) noexcept {
    return at.plus(svc::disc::kRedBookPregap).msf();
}

[[nodiscard]] constexpr std::byte control_of(const MacCdToc::Row& row) noexcept {
    return row.control.adr_control_byte();
}

[[nodiscard]] MacCdReply track_list(const MacCdToc& toc, svc::TrackNumber first) noexcept {
    constexpr svc::TrackCount kRows{60};
    constexpr std::byte kLeadOut{0xAA};
    const auto row = [](std::byte control, std::byte number, svc::Msf at) {
        return std::array{
            kZero,
            control,
            number,
            kZero,
            kZero,
            std::byte{at.m},
            std::byte{at.s},
            std::byte{at.f}
        };
    };
    ReplyWriter out;
    out.put(std::array{kZero, kZero, kOne, binary(toc.count.last_index().number())});
    const svc::TrackCount listed = std::min(toc.count, kRows);
    listed.for_each_index([&](svc::TrackIndex i) {
        const MacCdToc::Row& track = toc.rows[i];
        if (i.number() >= first)
            out.put(row(control_of(track), binary(i.number()), from_pregap(track.start)));
    });
    out.put(row(control_of(toc.rows[listed.last_index()]), kLeadOut, from_pregap(toc.lead_out)));
    out.close_length();
    return out.reply();
}

[[nodiscard]] MacCdReply session_list(const MacCdToc& toc) noexcept {
    const MacCdToc::Row& first = toc.rows[svc::TrackIndex{}];
    const svc::Msf at = from_pregap(first.start);
    constexpr auto kHead = bytes({0x00, 0x0A, 0x01, 0x01, 0x00});
    ReplyWriter out;
    out.put(kHead);
    out.put(
        std::array{
            control_of(first),
            kOne,
            kZero,
            kZero,
            std::byte{at.m},
            std::byte{at.s},
            std::byte{at.f}
        }
    );
    return out.reply();
}

[[nodiscard]] MacCdReply full_list(const MacCdToc& toc) noexcept {
    constexpr svc::TrackCount kRows{41};
    constexpr std::byte kFirstTrack{0xA0};
    constexpr std::byte kLastTrack{0xA1};
    constexpr std::byte kLeadOut{0xA2};
    const auto row = [](std::byte control, std::byte point, svc::Msf at) {
        return std::array{
            kOne,
            control,
            kZero,
            point,
            kZero,
            kZero,
            kZero,
            kZero,
            std::byte{at.m},
            std::byte{at.s},
            std::byte{at.f}
        };
    };
    const svc::TrackCount listed = std::min(toc.count, kRows);
    const std::byte lead = control_of(toc.rows[svc::TrackIndex{}]);
    ReplyWriter out;
    out.put(std::array{kZero, kZero, kOne, kOne});
    out.put(row(lead, kFirstTrack, svc::Msf{1, 0, 0}));
    out.put(row(lead, kLastTrack, svc::Msf{listed.bcd_byte(), 0, 0}));
    out.put(row(lead, kLeadOut, packed(from_pregap(toc.lead_out))));
    listed.for_each_index([&](svc::TrackIndex i) {
        const MacCdToc::Row& track = toc.rows[i];
        out.put(row(control_of(track), binary(i.number()), packed(from_pregap(track.start))));
    });
    out.close_length();
    return out.reply();
}

enum class TocForm : std::uint8_t { Tracks, Session, Full, TracksToo };

[[nodiscard]] TocForm toc_form(std::byte format) noexcept {
    constexpr unsigned kFormShift = 6;
    return static_cast<TocForm>(std::to_integer<unsigned>(format) >> kFormShift);
}

}

MacCdReply inquiry_reply() noexcept {
    constexpr auto kHead = bytes({0x05, 0x80, 0x02, 0x02, 0x31, 0x00, 0x00, 0x00});
    constexpr std::string_view kName{"SONY    CD-ROM CDU-8004 1.9a"};
    constexpr auto kTail = bytes(
        {0x00,
         0x00,
         0x00,
         0xD0,
         0x90,
         0x27,
         0x3E,
         0x01,
         0x04,
         0x91,
         0x00,
         0x18,
         0x06,
         0xF0,
         0xFE,
         0x00,
         0x00,
         0x00}
    );
    ReplyWriter out;
    out.put(kHead);
    out.put(infra::text_bytes(kName));
    out.put(kTail);
    return out.reply();
}

MacCdReply mode_sense_reply(
    std::byte page,
    proto::Lba last_sector,
    const MacCdPorts& ports
) noexcept {

    enum class Page : std::uint8_t { AudioControl = 0x0E, Capabilities = 0x2A, Apple = 0x30 };
    constexpr std::byte kPageBits{0x3F};
    constexpr std::string_view kApple{"APPLE COMPUTER, INC   "};
    constexpr auto kPage30 = bytes({0x30, 0x00});
    constexpr auto kPage0E = bytes({0x0E, 0x0E, 0x04, 0x00, 0x00, 0x00, 75, 75});
    constexpr auto kPage2A = bytes({0x2A, 0x18, 0x00, 0x00, 0x71, 0x00, 0x28, 0x03, 0x00,
                                    0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});

    constexpr std::size_t kHeader = 12;
    std::array<std::byte, sizeof(std::uint32_t)> last{};
    last_sector.store_be32(last);

    std::array<std::byte, 24> body{};
    std::span<const std::byte> page_bytes;
    switch (static_cast<Page>(page & kPageBits)) {
        case Page::AudioControl:
            std::ranges::copy(kPage0E, body.begin());
            std::ranges::copy(ports.bytes(), std::span(body).subspan<kPage0E.size()>().begin());
            page_bytes = std::span(body).first<16>();
            break;
        case Page::Capabilities:
            page_bytes = kPage2A;
            break;
        case Page::Apple:
            std::ranges::copy(kPage30, body.begin());
            std::ranges::copy(
                infra::text_bytes(kApple),
                std::span(body).subspan<kPage30.size()>().begin()
            );
            page_bytes = body;
            break;
    }
    ReplyWriter out;
    out.put(
        std::array{
            static_cast<std::byte>(kHeader + page_bytes.size() - 1),
            kZero,
            std::byte{0x80},
            std::byte{8},
            kZero,
            last[1],
            last[2],
            last[3],
            kZero,
            kZero,
            std::byte{0x08},
            kZero
        }
    );
    out.put(page_bytes);
    return out.reply();
}

MacCdReply toc_reply(const MacCdToc& toc, std::byte format, std::byte first) noexcept {
    switch (toc_form(format)) {
        case TocForm::Session:
            return session_list(toc);
        case TocForm::Full:
            return full_list(toc);
        case TocForm::Tracks:
        case TocForm::TracksToo:
            break;
    }
    return track_list(toc, svc::TrackNumber::truncating(std::to_integer<unsigned>(first)));
}

MacCdReply sony_toc_reply(const MacCdToc& toc, std::byte format, std::byte track) noexcept {

    constexpr std::size_t kRow = 4;
    constexpr std::size_t kLeadRow = 1;
    constexpr std::size_t kTrackRow = 2;
    constexpr std::size_t kLongReply = 400;
    constexpr std::byte kLong{0x80};
    std::array<std::array<std::byte, kRow>, kTrackRow + kMcdaTocTracks> table{};
    const svc::Msf lead = packed(toc.lead_out.msf());
    table[0] = {kOne, std::byte{toc.count.bcd_byte()}, kZero, kZero};
    table[kLeadRow] = {std::byte{lead.m}, std::byte{lead.s}, std::byte{lead.f}, kZero};
    for (std::size_t k = 0; k < kMcdaTocTracks; ++k) {
        const MacCdToc::Row& row = toc.row(svc::TrackIndex::truncating(k));
        const svc::Msf at = packed(row.start.msf());
        table[kTrackRow + k] = {control_of(row), std::byte{at.m}, std::byte{at.s}, std::byte{at.f}};
    }

    std::size_t from = 0;
    switch (toc_form(format)) {
        case TocForm::Session:
            from = kLeadRow;
            break;
        case TocForm::Full: {

            const std::size_t number = proto::PackedBcd{std::to_integer<std::uint8_t>(track)}
                                           .value();
            from = kTrackRow + std::min(std::max<std::size_t>(number, 1), kMcdaTocTracks) - 1;
            break;
        }
        case TocForm::Tracks:
        case TocForm::TracksToo:
            break;
    }
    const std::size_t rows = ((format & kLong) == kLong ? kLongReply : kRow) / kRow;
    ReplyWriter out;
    for (std::size_t i = 0; i < rows; ++i)
        out.put(table[std::min(from + i, table.size() - 1)]);
    return out.reply();
}

MacCdReply sub_channel_reply(const MacCdPosition& at, std::byte format, std::byte track) noexcept {
    constexpr std::byte kPlaying{0x11};
    constexpr std::byte kPaused{0x12};
    constexpr std::byte kStopped{0x13};
    constexpr std::byte kCatalogue{0x02};
    constexpr std::byte kTrackCode{0x03};
    std::byte status = kStopped;
    if (at.audio == MacCdAudio::Playing)
        status = kPlaying;
    if (at.audio == MacCdAudio::Paused)
        status = kPaused;

    ReplyWriter out;
    if (format == kCatalogue || format == kTrackCode) {

        out.put(
            std::array{
                kZero,
                status,
                kZero,
                std::byte{20},
                format,
                kZero,
                format == kTrackCode ? track : kZero
            }
        );
        return out.reply();
    }
    out.put(
        std::array{
            kZero,
            status,
            kZero,
            std::byte{12},
            kOne,
            at.control.adr_control_byte(),
            binary(at.track),
            kOne
        }
    );
    out.put(
        std::array{
            kZero,
            std::byte{at.absolute.m},
            std::byte{at.absolute.s},
            std::byte{at.absolute.f},
            kZero,
            std::byte{at.relative.m},
            std::byte{at.relative.s},
            std::byte{at.relative.f}
        }
    );
    return out.reply();
}

MacCdReply sony_sub_q_reply(const MacCdPosition& at) noexcept {
    const svc::Msf relative = packed(at.relative);
    const svc::Msf absolute = packed(at.absolute);
    ReplyWriter out;
    out.put(
        std::array{
            at.control.adr_control_byte(),
            std::byte{at.track.bcd_byte()},
            kOne,
            std::byte{relative.m},
            std::byte{relative.s},
            std::byte{relative.f},
            std::byte{absolute.m},
            std::byte{absolute.s},
            std::byte{absolute.f}
        }
    );
    return out.reply();
}

MacCdReply sony_audio_status_reply(const MacCdPosition& at, std::byte form) noexcept {
    constexpr std::byte kNoStatus{0xFF};
    const svc::Msf absolute = packed(at.absolute);
    const bool hidden = form == kOne;
    ReplyWriter out;
    out.put(
        std::array{
            hidden ? kNoStatus : wire_byte(at.audio),
            hidden ? kNoStatus : kZero,
            at.control.adr_control_byte(),
            std::byte{absolute.m},
            std::byte{absolute.s},
            std::byte{absolute.f}
        }
    );
    return out.reply();
}

}
