// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/bitstream_programmer.h"
#include "infra/span_cut.h"

#include "infra/seat.h"

#include <algorithm>
#include <cstring>
#include <variant>

#include "infra/byte_view.h"
#include "infra/path_text.h"

#include "app/front_end_image.h"
#include "app/stream_io.h"
#include "cores/tas/rom_digest.h"
#include "hal/source_image.h"
#include "hal/bridge_sequencer.h"
#include "infra/endian.h"
#include "hal/fpga_programmer.h"
#include "infra/prelude.h"
#include "svc/vfs.h"

namespace mister::app {

[[nodiscard]] Ex<PayloadWindow> container_window(
    std::span<const std::byte> hdr,
    proto::FileSize fsz
) {
    static constexpr char kMagic[6] = {'M', 'i', 'S', 'T', 'e', 'r'};
    static constexpr std::size_t kDeclaredAt = 12;
    if (fsz < kContainerHeader
        || hdr.size() < kContainerHeaderBytes
        || std::memcmp(hdr.data(), kMagic, sizeof(kMagic)) != 0) {
        return PayloadWindow{proto::kFileStart, fsz};
    }
    const auto word = infra::load_le<std::uint32_t>(
        hdr.subspan<kDeclaredAt, sizeof(std::uint32_t)>()
    );
    const proto::FileSize declared{word};
    if (declared > fsz - kContainerHeader) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), word});
    }
    return PayloadWindow{kPayloadAt, declared};
}

[[nodiscard]] Ex<PayloadWindow> read_payload_window(svc::IFile& f, proto::FileSize size) {
    if (size < kContainerHeader)
        return PayloadWindow{proto::kFileStart, size};
    std::array<std::byte, kContainerHeaderBytes> hdr{};
    if (auto r = stream_read(f, proto::kFileStart, std::span<std::byte>(hdr)); !r) {
        return std::unexpected(r.error());
    }
    return container_window(std::span<const std::byte>(hdr), size);
}

BitstreamProgrammer::VfsSourceImage::VfsSourceImage(
    const svc::Vfs& vfs,
    std::string_view rel,
    std::span<std::byte> buf
) noexcept
    : vfs_(vfs),
      rel_(rel),
      buf_(buf) {}

Ex<std::span<std::byte>> BitstreamProgrammer::VfsSourceImage::read_at(
    os::FileOffset at,
    std::span<std::byte> into
) {
    TASTY_SEAT_BODY(VfsSourceImage);
    if (auto o = open_(); !o)
        return std::unexpected(o.error());
    const proto::FileSize from = at - proto::kFileStart;
    if (from >= win_.length)
        return into.first(0);
    const auto n = std::min(win_.length - from, proto::FileSize::of(into));
    const std::span<std::byte> part = infra::affine::first(into, n);
    if (auto r = stream_read(*src_.f, win_.base + from, part); !r)
        return std::unexpected(r.error());
    return part;
}

Ex<std::span<std::byte>> BitstreamProgrammer::VfsSourceImage::read_manifest(
    std::span<std::byte> into
) {
    TASTY_SEAT_BODY(VfsSourceImage);
    constexpr std::string_view kRbf = ".rbf";
    constexpr std::string_view kJson = ".json";
    if (rel_.size() <= kRbf.size() || rel_.substr(rel_.size() - kRbf.size()) != kRbf)
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    infra::PathText name;
    if (!name.assign(rel_.substr(0, rel_.size() - kRbf.size())) || !name.append(kJson))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    auto m = stream_open(vfs_, name.view(), svc::OpenMode::ReadWhole);
    if (!m)
        return std::unexpected(m.error());
    if (m->size > proto::FileSize::of(into))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    const std::span<std::byte> whole = infra::affine::first(into, m->size);
    if (auto r = stream_read(*m->f, proto::kFileStart, whole); !r)
        return std::unexpected(r.error());
    return whole;
}

Ex<hal::RbfDigest> BitstreamProgrammer::VfsSourceImage::digest() {
    TASTY_SEAT_BODY(VfsSourceImage);
    if (auto o = open_(); !o)
        return std::unexpected(o.error());
    cores::tas::RomDigest sha{cores::tas::DigestKind::Sha256};
    for (proto::FileSize pos{}; pos < win_.length;) {
        const auto left = std::min(win_.length - pos, proto::FileSize::of(buf_));
        const std::span<std::byte> chunk = infra::affine::first(buf_, left);
        if (auto r = stream_read(*src_.f, win_.base + pos, chunk); !r)
            return std::unexpected(r.error());
        sha.update(infra::byte_cast<const std::uint8_t>(std::span<const std::byte>(chunk)));
        pos += proto::FileSize::of(chunk);
    }
    const cores::tas::DigestValue v = sha.finish();
    return hal::RbfDigest::of(std::span<const std::uint8_t, hal::RbfDigest::kBytes>(v.bytes));
}

Ex<void> BitstreamProgrammer::VfsSourceImage::open_() {
    if (src_.f)
        return {};
    auto src = stream_open(vfs_, rel_, svc::OpenMode::ReadWhole);
    if (!src)
        return std::unexpected(src.error());
    auto win = read_payload_window(*src->f, src->size);
    if (!win)
        return std::unexpected(win.error());
    src_ = std::move(*src);
    win_ = *win;
    return {};
}

Ex<void> BitstreamProgrammer::program(
    const ParkReceipt&,
    AllLeasesHome,
    std::string_view rel,
    infra::OptRef<IProgramGuard> guard,
    const hal::EntryVerdict& verdict
) {
    return run_(rel, guard, verdict);
}

Ex<void> BitstreamProgrammer::program_at_boot(
    AllLeasesHome,
    std::string_view rel,
    infra::OptRef<IProgramGuard> guard,
    const hal::EntryVerdict& verdict
) {

    if (verdict.as_enter() && names_sd_root_front_end(rel) && bridges_->adopt_boot_core())
        return bridges_->post_program(verdict);
    return run_(rel, guard, verdict);
}

bool BitstreamProgrammer::gates_entry() const noexcept {
    return programmer_->gates_entry();
}

Ex<hal::EntryVerdict> BitstreamProgrammer::admit(std::string_view rel) {
    VfsSourceImage source{*vfs_, rel, std::span<std::byte>(buf_)};
    return programmer_->admit(source);
}

Ex<hal::RbfDigest> BitstreamProgrammer::image_digest(std::string_view rel) {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    VfsSourceImage source{*vfs_, rel, std::span<std::byte>(buf_)};
    return source.digest();
}

bool BitstreamProgrammer::programmed() const {
    return programmer_->programmed();
}

Ex<void> BitstreamProgrammer::run_(
    std::string_view rel,
    infra::OptRef<IProgramGuard> guard,
    const hal::EntryVerdict& admitted
) {
    auto src = stream_open(*vfs_, rel, svc::OpenMode::ReadWhole);
    if (!src)
        return std::unexpected(src.error());

    auto win = read_payload_window(*src->f, src->size);
    if (!win)
        return std::unexpected(win.error());

    if (win->length == proto::FileSize{}) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    if (guard) {
        if (auto stopped = guard->proof(); !stopped)
            return std::unexpected(stopped.error());
    }
    if (auto r = bridges_->pre_program(); !r)
        return std::unexpected(r.error());
    bridges_down_ = true;
    if (auto r = programmer_->drive_to_rest(programmer_->program_begin()); !r) {
        return std::unexpected(r.error());
    }

    const auto enter = admitted.as_enter();
    cores::tas::RomDigest sha{cores::tas::DigestKind::Sha256};
    for (proto::FileSize pos{}; pos < win->length;) {
        const auto left = std::min(win->length - pos, proto::FileSize{chunk_bytes_});
        const std::span<std::byte> chunk = infra::affine::first(std::span<std::byte>(buf_), left);
        if (auto r = stream_read(*src->f, win->base + pos, chunk); !r) {
            programmer_->program_abort();
            return std::unexpected(r.error());
        }
        if (enter)
            sha.update(infra::byte_cast<const std::uint8_t>(std::span<const std::byte>(chunk)));
        if (auto r = programmer_->program_chunk(chunk); !r) {
            return std::unexpected(r.error());
        }
        pos += proto::FileSize::of(chunk);
    }
    if (enter) {
        const cores::tas::DigestValue v = sha.finish();
        if (!(hal::RbfDigest::of(std::span<const std::uint8_t, hal::RbfDigest::kBytes>(v.bytes))
              == enter->rbf)) {
            programmer_->program_abort();
            return std::unexpected(Error{Errc::manifest_mismatch, ERR_SITE(), 0});
        }
    }

    if (auto r = programmer_->drive_to_rest(programmer_->program_end()); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = bridges_->post_program(admitted); !r)
        return std::unexpected(r.error());
    bridges_down_ = false;
    return {};
}

void BitstreamProgrammer::serve_scanout() noexcept {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    bridges_->serve_scanout();
}

bool BitstreamProgrammer::scanout_unread() const noexcept {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    return bridges_->scanout_unread();
}

void BitstreamProgrammer::blank_scanout() noexcept {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    bridges_->blank_scanout();
}

void BitstreamProgrammer::restore_scanout(hal::AfterBlack after) noexcept {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    bridges_->restore_scanout(after);
}

void BitstreamProgrammer::serve_rate(hal::RateMethod method) noexcept {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    bridges_->serve_rate(method);
}

std::optional<os::Deadline> BitstreamProgrammer::rate_due() const noexcept {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    return bridges_->rate_due();
}

bool BitstreamProgrammer::rate_offered() const noexcept {
    TASTY_SEAT_BODY(BitstreamProgrammer);
    return bridges_->rate_offered();
}

}
