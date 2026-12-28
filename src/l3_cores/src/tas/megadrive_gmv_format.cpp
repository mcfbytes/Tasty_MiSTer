// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/megadrive_gmv_format.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "cores/tas/movie_archive.h"
#include "cores/tas/movie_refusal.h"
#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "svc/file.h"
#include "svc/vfs.h"

namespace mister::cores::tas {
namespace {

using CR = MovieRefusal;
using Pad = MegaDriveMovieCodec::Pad;

constexpr std::size_t kGmvHead = 64;
constexpr proto::FileSize kGmvHeadBytes{kGmvHead};
constexpr std::string_view kGmvMagic = "Gens Movie TEST";
constexpr std::size_t kGmvChunkFrames = 256;
constexpr std::size_t kGmvLineMax = 2 * 12 + 4;

constexpr std::size_t kGmvFrameBytes = 3;
constexpr proto::FileSize kGmvFrame{kGmvFrameBytes};

struct Line {
    std::array<char, kGmvLineMax> c{};
};

struct GmvFrames {
    std::uint64_t v = 0;
    using affine_count = GmvFrames;

    template <class B>
        requires(sizeof(B) == 1)
    [[nodiscard]] static constexpr GmvFrames held_by(std::span<B> raw) noexcept {
        return GmvFrames{raw.size() / kGmvFrameBytes};
    }

    [[nodiscard]] static constexpr GmvFrames in_body(proto::FileSize body) noexcept {
        return GmvFrames{body.whole_records(kGmvFrame)};
    }

    template <class B>
        requires(sizeof(B) == 1)
    [[nodiscard]] constexpr std::span<B> first_in(std::span<B> raw) const noexcept {
        return raw.first(static_cast<std::size_t>(v * kGmvFrameBytes));
    }

    [[nodiscard]] constexpr proto::FileSize file_bytes() const noexcept { return kGmvFrame * v; }

    [[nodiscard]] constexpr GmvFrames min(GmvFrames other) const noexcept {
        return other < *this ? other : *this;
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    friend constexpr bool operator==(GmvFrames, GmvFrames) = default;
    friend constexpr auto operator<=>(GmvFrames, GmvFrames) = default;
};

constexpr GmvFrames kGmvChunk{kGmvChunkFrames};

struct GmvPlayers {
    Pad p1 = Pad::Three;
    Pad p2 = Pad::Three;

    [[nodiscard]] Pad layout() const noexcept {
        return p1 == Pad::Six || p2 == Pad::Six ? Pad::Six : Pad::Three;
    }

    [[nodiscard]] bool six() const noexcept { return layout() == Pad::Six; }
};

struct GmvLine {
    proto::FileSize bytes;

    [[nodiscard]] static GmvLine of(const GmvPlayers& players) noexcept {
        constexpr std::size_t kLogPorts = 2;
        constexpr std::size_t kLineFraming = 4;
        return GmvLine{proto::FileSize{
            kLogPorts * MegaDriveBk2Format::columns_of(players.layout()).size() + kLineFraming
        }};
    }

    [[nodiscard]] constexpr GmvFrames frame_at(proto::FileSize text) const noexcept {
        return GmvFrames{text.whole_records(bytes)};
    }

    [[nodiscard]] constexpr proto::FileSize into_line(proto::FileSize text) const noexcept {
        return text.bytes_past_whole(bytes);
    }

    [[nodiscard]] constexpr proto::FileSize text_of(GmvFrames n) const noexcept {
        return bytes * n.v;
    }

    [[nodiscard]] std::span<const char> of_line(const Line& one) const noexcept {
        return infra::affine::first(std::span<const char>(one.c), bytes);
    }
};

class GmvText final : public svc::IFile {
public:
    GmvText(
        std::unique_ptr<svc::IFile> file,
        GmvFrames frames,
        std::string head,
        GmvPlayers players
    )
        : file_(std::move(file)),
          frames_(frames),
          head_(std::move(head)),
          players_(players),
          line_(GmvLine::of(players)) {}

    [[nodiscard]] Ex<infra::ByteCount> read_at(
        proto::FileOffset pos,
        std::span<std::byte> dst
    ) override {
        return text_at_(pos, dst);
    }

    [[nodiscard]] Ex<infra::ByteCount> write_at(
        proto::FileOffset,
        std::span<const std::byte>
    ) override {
        return std::unexpected(Error{Errc::io, ERR_SITE(), static_cast<std::uint32_t>(EROFS)});
    }

    [[nodiscard]] Ex<svc::FileSize> size() const override {
        return svc::FileSize{head_.size()} + line_.text_of(frames_);
    }

    [[nodiscard]] Ex<void> flush() override { return {}; }

private:
    [[nodiscard]] Ex<infra::ByteCount> text_at_(proto::FileOffset pos, std::span<std::byte> dst) {
        const proto::FileSize head{head_.size()};
        std::size_t done = 0;
        if (head.holds(pos)) {
            const auto rest = infra::affine::from(infra::text_bytes(head_), pos);
            const std::size_t n = std::min(dst.size(), rest.size());
            std::copy_n(rest.data(), n, dst.data());
            done = n;
        }
        while (done < dst.size()) {
            const proto::FileSize into = (pos + proto::FileSize{done}) - (proto::kFileStart + head);
            const GmvFrames f = line_.frame_at(into);
            const proto::FileSize skip = line_.into_line(into);
            if (f >= frames_)
                break;
            const proto::FileSize wanted = proto::FileSize{dst.size() - done} + skip;
            const GmvFrames
                count = (frames_ - f).min(kGmvChunk).min(line_.frame_at(wanted) + GmvFrames{1});
            std::array<std::byte, kGmvFrameBytes * kGmvChunkFrames> raw{};
            const std::span<std::byte> req = count.first_in(std::span<std::byte>(raw));
            const auto got = file_->read_at(
                proto::kFileStart + kGmvHeadBytes + f.file_bytes(),
                req
            );
            if (!got)
                return std::unexpected(got.error());
            const std::span<const std::byte> records = got->first_in(req);
            const GmvFrames whole = GmvFrames::held_by(records);
            if (whole.empty())
                break;
            std::array<char, kGmvChunkFrames * kGmvLineMax> text{};
            char* out = text.data();
            for (auto rec = whole.first_in(records); !rec.empty();
                 rec = rec.subspan(kGmvFrameBytes)) {
                const Line one = render_(rec.data());
                out = std::ranges::copy(line_.of_line(one), out).out;
            }
            const std::span<const char> lines{text.data(), out};
            const std::span<const char> part = infra::affine::first_clamped(
                infra::affine::from(lines, skip),
                proto::FileSize{dst.size() - done}
            );
            std::copy_n(std::as_bytes(part).data(), part.size(), dst.data() + done);
            done += part.size();
            if (whole < count)
                break;
        }
        return infra::ByteCount{done};
    }

    [[nodiscard]] Line render_(const std::byte* b) const {
        constexpr std::size_t kThreeButtonBits = 8;
        constexpr std::size_t kLogPorts = 2;
        constexpr std::size_t kXyzmBits = 4;
        constexpr std::size_t kGmvXyzmAt = 2;
        Line out{};
        std::size_t at = 0;
        out.c[at++] = '|';
        for (unsigned p = 0; p < kLogPorts; ++p) {
            const Pad kind = p == 0 ? players_.p1 : players_.p2;
            const std::byte pad = b[p];
            const std::byte xyzm = b[kGmvXyzmAt] >> (kXyzmBits * p);
            for (std::size_t i = 0; i < kThreeButtonBits; ++i)
                out.c[at++] = ((pad >> i) & std::byte{1}) != std::byte{}
                    ? '.'
                    : MegaDriveBk2Format::kPadNames[i].mnemonic;
            if (players_.six()) {
                for (std::size_t i = 0; i < kXyzmBits; ++i) {
                    const bool down = kind == Pad::Six
                        && ((xyzm >> i) & std::byte{1}) == std::byte{};
                    out.c[at++] = down
                        ? MegaDriveBk2Format::kPadNames[kThreeButtonBits + i].mnemonic
                        : '.';
                }
            }
            out.c[at++] = '|';
        }
        out.c[at] = '\n';
        return out;
    }

    std::unique_ptr<svc::IFile> file_;
    GmvFrames frames_;
    std::string head_;
    GmvPlayers players_;
    GmvLine line_;
};

std::string pad_key(unsigned player, const GmvPlayers& players) {
    std::string k = "#";
    for (const MegaDriveBk2Format::PadName& column :
         MegaDriveBk2Format::columns_of(players.layout())) {
        k += 'P';
        k += static_cast<char>('0' + player);
        k += ' ';
        k += column.name;
        k += '|';
    }
    return k;
}

}

Ex<std::unique_ptr<svc::IFile>> open_gmv_text(std::unique_ptr<svc::IFile> gmv) {
    constexpr std::size_t kGmvVersionAt = 0x0F;
    constexpr std::size_t kGmvRerecordsAt = 0x10;
    constexpr std::size_t kGmvRerecordsBytes = 4;
    constexpr std::size_t kGmvPlayer1At = 0x14;
    constexpr std::size_t kGmvPlayer2At = 0x15;
    constexpr std::size_t kGmvFlagsAt = 0x16;
    constexpr unsigned kMultitapFirstPlayer = 1;
    constexpr unsigned kMaxPlayers = 2;
    const auto size = gmv->size();
    if (!size)
        return std::unexpected(size.error());
    if (*size < kGmvHeadBytes)
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
    std::array<std::byte, kGmvHead> h{};
    const auto got = gmv->read_at(proto::kFileStart, h);
    if (!got)
        return std::unexpected(got.error());
    if (*got != infra::ByteCount{h.size()})
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));
    const auto byte = [&](std::size_t i) {
        return static_cast<unsigned>(h[i]);
    };
    if (infra::as_text(std::span(h).first(kGmvMagic.size())) != kGmvMagic)
        return std::unexpected(movie_refusal(CR::NotAMovie, ERR_SITE()));

    const GmvPlayers players{
        byte(kGmvPlayer1At) == '6' ? Pad::Six : Pad::Three,
        byte(kGmvPlayer2At) == '6' ? Pad::Six : Pad::Three
    };

    const GmvFrames frames = GmvFrames::in_body(size->after_header(kGmvHeadBytes));
    if (GmvLine::of(players).text_of(frames) > proto::FileSize{MovieArchiveFormat::kLogMax})
        return std::unexpected(movie_refusal(CR::TooLong, ERR_SITE()));
    const auto rerecords = infra::load_le<std::uint32_t>(
        std::span(h).subspan<kGmvRerecordsAt, kGmvRerecordsBytes>()
    );
    std::string head = "GmvVersion "
        + std::to_string(byte(kGmvVersionAt))
        + "\nGmvRerecords "
        + std::to_string(rerecords)
        + "\nGmvPlayers "
        + std::to_string(byte(kGmvPlayer1At))
        + " "
        + std::to_string(byte(kGmvPlayer2At))
        + "\nGmvFlags "
        + std::to_string(byte(kGmvFlagsAt))
        + "\nLogKey:"
        + pad_key(kMultitapFirstPlayer, players)
        + pad_key(kMaxPlayers, players)
        + "\n";
    return std::unique_ptr<svc::IFile>(
        std::make_unique<GmvText>(std::move(gmv), frames, std::move(head), players)
    );
}

Ex<std::unique_ptr<svc::IFile>> MegaDriveGmvFormat::open_movie(
    const svc::Vfs& vfs,
    std::string_view path
) const {
    auto f = vfs.open(path, svc::OpenMode::Read);

    if (!f && f.error().code == Errc::bad_format)
        return std::unexpected(movie_refusal(MovieRefusal::Archive, ERR_SITE()));
    if (!f)
        return std::unexpected(f.error());
    return open_gmv_text(std::move(*f));
}

bool MegaDriveGmvFormat::rom_matches(const DigestValue& d, const MovieFacts& f) const noexcept {
    (void)d;
    return !f.digest;
}

}
