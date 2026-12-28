// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/snes/snes_loader.h"
#include "infra/byte_view.h"
#include "infra/crc32.h"
#include "infra/span_cut.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "cores/core_profile.h"
#include "cores/snes/snes_rom_file.h"
#include "cores/snes/snes_spliced_file.h"
#include "hal/reg_field.h"
#include "infra/ascii.h"
#include "infra/byte_offset.h"
#include "infra/endian.h"
#include "infra/indexed_array.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/games_home.h"

namespace mister::cores::snes {

detail::SnesRomFile::SnesRomFile(
    std::unique_ptr<svc::IFile> raw,
    ImageExtent extent,
    std::array<std::uint8_t, kHeaderBlockBytes> header
)
    : raw_(std::move(raw)),
      extent_(extent),
      header_(header) {}

Ex<infra::ByteCount> detail::SnesRomFile::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(SnesRomFile);
    const proto::FileSize whole = proto::FileSize{kHeaderBlockBytes} + extent_.padded;
    if (!whole.holds(at))
        return infra::ByteCount{};
    const proto::FileSize want = at.remaining_in(whole).min(proto::FileSize::of(dst));
    std::span<std::byte> out = dst;
    proto::FileSize left = want;
    proto::FileOffset here = at;
    if (here < kHeaderEnd) {
        const std::span<const std::uint8_t> from = infra::affine::from(
            std::span<const std::uint8_t>(header_),
            here
        );
        const std::span<const std::uint8_t> part = infra::affine::first(
            from,
            (kHeaderEnd - here).min(left)
        );
        std::memcpy(out.data(), part.data(), part.size());
        out = out.subspan(part.size());
        left = left.after_header(proto::FileSize::of(part));
        here = kHeaderEnd;
    }
    while (!left.empty()) {
        const proto::FileSize pos = here - kHeaderEnd;
        proto::FileSize src = pos;
        proto::FileSize take = left;
        if (pos >= extent_.payload) {
            const MirrorRun run = mirror_run(
                pos.file_word<std::uint32_t>(),
                extent_.payload.file_word<std::uint32_t>(),
                extent_.padded.file_word<std::uint32_t>()
            );
            src = proto::FileSize{run.src};
            take = take.min(proto::FileSize{run.len});
        } else {
            take = take.min(extent_.payload - pos);
        }
        const std::span<std::byte> piece = infra::affine::first(out, take);
        if (auto r = raw_->read_exact_at(proto::kFileStart + (extent_.image_at + src), piece); !r) {
            return std::unexpected(r.error());
        }
        out = out.subspan(piece.size());
        left = left.after_header(proto::FileSize::of(piece));
        here = here + take;
    }
    return infra::ByteCount{infra::affine::first(dst, want - left).size()};
}

Ex<infra::ByteCount> detail::SnesRomFile::write_at(proto::FileOffset, std::span<const std::byte>) {
    TASTY_SEAT_BODY(SnesRomFile);
    return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
}

Ex<proto::FileSize> detail::SnesRomFile::size() const {
    TASTY_SEAT_BODY(SnesRomFile);
    return proto::FileSize{kHeaderBlockBytes} + extent_.padded;
}

Ex<void> detail::SnesRomFile::flush() {
    TASTY_SEAT_BODY(SnesRomFile);
    return {};
}

detail::SnesSplicedFile::SnesSplicedFile(
    Files files,
    std::vector<std::uint8_t> held,
    std::vector<SplicePiece> pieces
)
    : picked_(std::move(files.picked)),
      bios_(std::move(files.bios)),
      held_(std::move(held)),
      pieces_(std::move(pieces)) {
    for (const SplicePiece& piece : pieces_)
        total_ = total_ + piece.bytes;
}

Ex<void> detail::SnesSplicedFile::read_piece_(
    const SplicePiece& piece,
    proto::FileSize at,
    std::span<std::byte> dst
) {
    TASTY_SEAT_BODY(SnesSplicedFile);
    if (piece.from == SpliceSource::Held) {
        const std::span<const std::uint8_t> from = infra::affine::from(
            std::span<const std::uint8_t>(held_),
            at
        );
        const std::span<const std::uint8_t> part = infra::affine::first(
            from,
            proto::FileSize::of(dst)
        );
        std::memcpy(dst.data(), part.data(), part.size());
        return {};
    }
    svc::IFile& file = piece.from == SpliceSource::Picked ? *picked_ : *bios_;
    return file.read_exact_at(proto::kFileStart + at, dst);
}

Ex<infra::ByteCount> detail::SnesSplicedFile::read_at(
    proto::FileOffset at,
    std::span<std::byte> dst
) {
    TASTY_SEAT_BODY(SnesSplicedFile);
    if (!total_.holds(at))
        return infra::ByteCount{};
    const proto::FileSize want = at.remaining_in(total_).min(proto::FileSize::of(dst));
    std::span<std::byte> out = dst;
    proto::FileSize left = want;
    proto::FileOffset here = at;
    proto::FileOffset start = proto::kFileStart;
    for (const SplicePiece& piece : pieces_) {
        const proto::FileOffset end = start + piece.bytes;
        if (!left.empty() && here < end) {
            const proto::FileSize skip = here - start;
            const proto::FileSize take = piece.bytes.after_header(skip).min(left);
            const std::span<std::byte> part = infra::affine::first(out, take);
            if (auto r = read_piece_(piece, piece.at + skip, part); !r) {
                return std::unexpected(r.error());
            }
            out = out.subspan(part.size());
            left = left.after_header(proto::FileSize::of(part));
            here = here + take;
        }
        start = end;
    }
    return infra::ByteCount{infra::affine::first(dst, want - left).size()};
}

Ex<infra::ByteCount> detail::SnesSplicedFile::write_at(
    proto::FileOffset,
    std::span<const std::byte>
) {
    TASTY_SEAT_BODY(SnesSplicedFile);
    return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
}

Ex<proto::FileSize> detail::SnesSplicedFile::size() const {
    TASTY_SEAT_BODY(SnesSplicedFile);
    return total_;
}

Ex<void> detail::SnesSplicedFile::flush() {
    TASTY_SEAT_BODY(SnesSplicedFile);
    return {};
}

SnesLoader::SnesLoader(const LoaderContext& ctx) noexcept
    : vfs_(infra::OptRef<const svc::Vfs>{ctx.vfs}),
      home_(ctx.folders.or_of(ctx.profile).home) {}

Ex<LoadPlan> SnesLoader::plan(const LoadAsk&, const proto::StatusWord&) {
    TASTY_SEAT_BODY(SnesLoader);
    return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
}

SnesLoader::Analysis SnesLoader::analyze_(std::span<const std::uint8_t> image) noexcept {
    Analysis out{};

    out.addr = find_header(image);

    const auto sig = kSignatureProbe.slice(image, kImageStart, kHeaderWindow);
    const auto sig_is = [&](std::span<const std::uint8_t> magic) {
        return sig.size() >= magic.size() && std::ranges::equal(sig.first(magic.size()), magic);
    };
    out.sniff.bsx_bios = sig_is(infra::text_bytes<const std::uint8_t>(kBsxBiosMagic));
    out.sniff.cc92 = sig_is(kCc92Signature);
    out.sniff.pf94 = sig_is(kPf94TenKSignature) || sig_is(kPf94OneMSignature);

    const SufamiScan scan = sufami_walk(image);
    out.sniff.sufami_bios = scan.bios;
    out.sniff.sufami_base = scan.base;
    out.sniff.sufami_turbo = scan.turbo;
    if (scan.base)
        out.addr = scan.addr;
    return out;
}

Ex<SnesLoader::RomShape> SnesLoader::shape_of_(svc::IFile& file, proto::FileSize size) {
    TASTY_SEAT_BODY(SnesLoader);

    constexpr proto::FileSize kMaxRomBytes{std::numeric_limits<std::uint32_t>::max()};
    if (size > kMaxRomBytes)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});

    const proto::FileSize base = copier_offset(size);
    const proto::FileSize payload = size.after_header(base);
    std::vector<std::uint8_t> image = payload.zeroed<std::vector<std::uint8_t>>();
    if (!image.empty()) {
        if (auto r = file.read_exact_at(
                proto::kFileStart + base,
                std::as_writable_bytes(std::span(image))
            );
            !r) {
            return std::unexpected(r.error());
        }
    }

    const Analysis analysis = analyze_(image);
    TypingBytes typing{};
    const bool typed = analysis.addr != kNoHeader;
    if (typed) {
        typing = type_cart(
            typing_window(image, analysis.addr),
            analysis.addr,
            payload.file_word<std::uint32_t>(),
            analysis.sniff
        );
    }
    return RomShape{
        .header = header_block(
            analysis.addr,
            payload.file_word<std::uint32_t>(),
            typed ? &typing : nullptr
        ),
        .base = base,
        .payload = payload,
        .padded = proto::FileSize{mirrored_size(payload.file_word<std::uint32_t>())},
        .key = svc::Crc32{infra::crc32_update(0, image)}
    };
}

namespace {

constexpr std::string_view kBiosName = "bsx_bios.rom";

constexpr proto::FileSize kRegs{256};
constexpr proto::FileSize kSpcHead{kRegs + kRegs};

constexpr proto::FileSize kBsKiB{1024};
constexpr proto::FileSize kBsCopierHeader{512};

constexpr proto::FileSize kChunk{4096};

struct BsPatchWindow {
    proto::FileSize end;
    std::array<std::uint8_t, 2> kinds;
};

constexpr std::array<BsPatchWindow, 2> kBsPatchWindows{{
    {proto::FileSize{0x8000}, {0x20, 0x30}},
    {proto::FileSize{0x10000}, {0x21, 0x31}},
}};

constexpr infra::ByteOffset kBsSizeAt{0xFD0};
constexpr infra::ByteOffset kBsBlockAt{0xFD4};
constexpr infra::ByteOffset kBsKindAt{0xFD8};
constexpr infra::ByteOffset kBsFlagsAt{0xFDA};

constexpr hal::RegField<std::uint32_t> kBsSizeLow{0, 0xFF};
constexpr hal::RegField<std::uint32_t> kBsSizeHigh{8, 0xFFFFFF};
constexpr std::uint32_t kBsSizeBadLow = 0xF0;
constexpr hal::RegField<std::uint16_t> kBsBlockTop{15, 0x1};
constexpr std::uint8_t kBsFlags = 0x33;

constexpr proto::FileSize kSmallBs{256 * 1024};
constexpr proto::FileSize kMidBs{512 * 1024};
constexpr std::uint32_t kBsSmallWord = 0x03;
constexpr std::uint32_t kBsMidWord = 0x0F;
constexpr std::uint32_t kBsLargeWord = 0xFF;

bool patch_bs_chunk(
    std::span<std::uint8_t> chunk,
    const BsPatchWindow& window,
    proto::FileSize file_size
) {
    if (std::ranges::find(window.kinds, infra::at_index(chunk, kBsKindAt)) == window.kinds.end())
        return false;
    const std::span<std::uint8_t, 4> size = infra::affine::from(chunk, kBsSizeAt).first<4>();
    const std::uint32_t size_word = infra::load_le<std::uint32_t>(size);
    if (kBsSizeLow.get(size_word) == kBsSizeBadLow
        || kBsSizeHigh.get(size_word) == kBsSizeHigh.mask) {
        const std::uint32_t fixed = file_size <= kSmallBs ? kBsSmallWord
            : file_size <= kMidBs                         ? kBsMidWord
                                                          : kBsLargeWord;
        infra::store_le<std::uint32_t>(size, fixed);
    }
    const std::span<std::uint8_t, 2> block = infra::affine::from(chunk, kBsBlockAt).first<2>();
    if (kBsBlockTop.test(infra::load_le<std::uint16_t>(block)))
        infra::store_le<std::uint16_t>(block, std::numeric_limits<std::uint16_t>::max());
    infra::at_index(chunk, kBsFlagsAt) = kBsFlags;
    return true;
}

}

Ex<std::unique_ptr<svc::IFile>> SnesLoader::open_bios_(std::string_view picked) const {
    TASTY_SEAT_BODY(SnesLoader);
    if (!vfs_)
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    const svc::Vfs& vfs = *vfs_;
    std::string beside{infra::dir_prefix(picked)};
    beside += kBiosName;
    if (auto f = vfs.open(beside, svc::OpenMode::Read))
        return std::move(*f);

    auto f = vfs.open(
        svc::games_dir(home_.view(), vfs) + '/' + std::string(kBiosName),
        svc::OpenMode::Read
    );
    if (!f)
        return std::unexpected(f.error());
    return std::move(*f);
}

Ex<std::unique_ptr<svc::IFile>> SnesLoader::source_bs_(
    const LoadAsk& ask,
    std::unique_ptr<svc::IFile> raw
) {
    TASTY_SEAT_BODY(SnesLoader);
    auto bios = open_bios_(ask.path);
    if (!bios) {
        bios_missing_ = true;
        return std::unexpected(bios.error());
    }
    const auto bios_size = (*bios)->size();
    if (!bios_size)
        return std::unexpected(bios_size.error());
    const auto shape = shape_of_(**bios, *bios_size);
    if (!shape)
        return std::unexpected(shape.error());

    std::vector<std::uint8_t> held(shape->header.begin(), shape->header.end());
    std::vector<detail::SplicePiece> pieces;
    pieces.push_back(
        {detail::SpliceSource::Held, proto::FileSize{}, proto::FileSize{kHeaderBlockBytes}}
    );
    pieces.push_back({detail::SpliceSource::Bios, proto::FileSize{}, *bios_size});

    const proto::FileSize base = ask.size.bytes_past_whole(kBsKiB) == kBsCopierHeader
        ? kBsCopierHeader
        : proto::FileSize{};
    proto::FileSize cursor = base;
    if (base.empty()) {
        for (const BsPatchWindow& window : kBsPatchWindows) {
            if (ask.size < window.end)
                break;
            const proto::FileSize at = window.end.after_header(kChunk);
            std::vector<std::uint8_t> chunk = kChunk.zeroed<std::vector<std::uint8_t>>();
            if (auto r = raw->read_exact_at(
                    proto::kFileStart + at,
                    std::as_writable_bytes(std::span(chunk))
                );
                !r) {
                return std::unexpected(r.error());
            }
            if (!patch_bs_chunk(chunk, window, ask.size))
                continue;
            pieces.push_back({detail::SpliceSource::Picked, cursor, at.after_header(cursor)});
            pieces.push_back(
                {detail::SpliceSource::Held, proto::FileSize::of(std::span(held)), kChunk}
            );
            held.insert(held.end(), chunk.begin(), chunk.end());
            cursor = at + kChunk;
        }
    }
    pieces.push_back({detail::SpliceSource::Picked, cursor, ask.size.after_header(cursor)});
    return keyed_(
        std::make_unique<detail::SnesSplicedFile>(
            detail::SnesSplicedFile::Files{.picked = std::move(raw), .bios = std::move(*bios)},
            std::move(held),
            std::move(pieces)
        ),
        proto::FileSize{kHeaderBlockBytes} + *bios_size
    );
}

Ex<std::unique_ptr<svc::IFile>> SnesLoader::source_spc_(
    const LoadAsk& ask,
    std::unique_ptr<svc::IFile> raw
) {
    TASTY_SEAT_BODY(SnesLoader);

    constexpr proto::FileSize kRam{64 * 1024};
    if (ask.size < kRam + kRegs + kRegs)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    std::vector<detail::SplicePiece> pieces;
    pieces.push_back({detail::SpliceSource::Picked, proto::FileSize{}, kRegs});
    pieces.push_back({detail::SpliceSource::Picked, kRam + kRegs, kRegs});
    pieces.push_back({detail::SpliceSource::Picked, kRegs, kRam});
    return std::make_unique<detail::SnesSplicedFile>(
        detail::SnesSplicedFile::Files{.picked = std::move(raw), .bios = nullptr},
        std::vector<std::uint8_t>{},
        std::move(pieces)
    );
}

Ex<std::unique_ptr<svc::IFile>> SnesLoader::keyed_(
    std::unique_ptr<svc::IFile> made,
    proto::FileSize from
) {
    TASTY_SEAT_BODY(SnesLoader);
    const auto size = made->size();
    if (!size)
        return std::unexpected(size.error());
    const proto::FileSize sent = size->after_header(from);
    proto::FileSize at = from + proto::FileSize{crc32_header_skip(sent.file_word<std::uint64_t>())};
    std::vector<std::byte> chunk = kChunk.zeroed<std::vector<std::byte>>();
    std::uint32_t crc = 0;
    while (at < *size) {
        const std::span<std::byte> piece = infra::affine::first(
            std::span<std::byte>(chunk),
            size->after_header(at).min(kChunk)
        );
        if (auto r = made->read_exact_at(proto::kFileStart + at, piece); !r) {
            return std::unexpected(r.error());
        }
        crc = infra::crc32_update(crc, infra::byte_cast<const std::uint8_t>(piece));
        at = at + proto::FileSize::of(piece);
    }
    key_ = svc::Crc32{crc};
    return made;
}

Ex<std::unique_ptr<svc::IFile>> SnesLoader::source(
    const LoadAsk& ask,
    std::unique_ptr<svc::IFile> raw
) {
    TASTY_SEAT_BODY(SnesLoader);
    if (raw == nullptr)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    key_.reset();
    bios_missing_ = false;

    if (ask.size.empty())
        return raw;
    const std::string_view ext = infra::suffix_from_last_dot(ask.path);
    if (ext.empty())
        return raw;
    const bool rom_arm = ask.index.fio_byte() == proto::FioIndexByte{}
        || infra::ieq(ext, ".SMC")
        || infra::ieq(ext, ".SFC")
        || infra::ieq(ext, ".BIN");
    if (!rom_arm) {
        if (infra::ieq(ext, ".BS"))
            return source_bs_(ask, std::move(raw));
        if (infra::ieq(ext, ".SPC")) {
            auto spc = source_spc_(ask, std::move(raw));
            if (!spc)
                return spc;
            return keyed_(std::move(*spc), kSpcHead);
        }
        return raw;
    }
    auto shape = shape_of_(*raw, ask.size);
    if (!shape)
        return std::unexpected(shape.error());
    key_ = shape->key;
    return std::make_unique<detail::SnesRomFile>(
        std::move(raw),
        detail::ImageExtent{
            .image_at = shape->base,
            .payload = shape->payload,
            .padded = shape->padded
        },
        shape->header
    );
}

}
