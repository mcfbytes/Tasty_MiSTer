// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/chd_backing.h"

#include <cstdint>
#include <cstring>
#include <optional>

#include "disc_lex.h"
#include "infra/prelude.h"

namespace mister::svc::disc {

using namespace disc::detail;

namespace {

std::optional<ChdUnit> chd_sector_pos(const Track& t, Lba lba) noexcept {
    const std::int64_t pos = static_cast<std::int64_t>(lba.v) + t.offset;
    if (pos < 0)
        return std::nullopt;
    return ChdUnit{static_cast<std::uint32_t>(pos)};
}

[[nodiscard]] Ex<void> copy_range(
    std::span<const std::byte> hunk,
    infra::ByteCount base,
    std::span<std::byte> out
) {
    const std::span<const std::byte> rest = base.past_in(hunk);
    if (rest.size() < out.size()) {
        return std::unexpected(
            Error{Errc::short_read, ERR_SITE(), static_cast<std::uint32_t>(base.size())}
        );
    }
    std::ranges::copy(rest.first(out.size()), out.begin());
    return {};
}

}

Ex<void> ChdBacking::attach(ChdHandles handles) {
    const ChdGeometry geo = handles.primary->geometry();
    if (geo.hunk_extent() == 0 || geo.hunk_bytes < geo.unit_bytes.bytes_of(proto::BlockCount{1})) {
        return std::unexpected(geo.hunk_bytes.refusal(Errc::bad_format, ERR_SITE()));
    }

    if (geo.unit_bytes != proto::BlockSize{kFullFrameBytes}) {
        return std::unexpected(geo.unit_bytes.refusal(Errc::bad_format, ERR_SITE()));
    }
    geo_ = geo;

    const std::size_t hunk_bytes = geo.hunk_extent();
    hunk_buf_ = std::make_unique<std::byte[]>(hunk_bytes);
    hunk_memo_ = HunkIndex::none();
    chd_ = std::move(handles.primary);

    if (handles.prefetch != nullptr) {
        if (prefetch_ && prefetch_->attach(std::move(handles.prefetch), geo)) {
            prefetch_depth_ = prefetch_->depth();
        } else {
            prefetch_refusals_.add();
        }
    }
    return {};
}

void ChdBacking::release() noexcept {
    chd_.reset();
    hunk_buf_.reset();
    geo_ = ChdGeometry{};
    hunk_memo_ = HunkIndex::none();
    prefetch_depth_ = HunkCount{};
    sync_decompress_ = {};
}

Ex<void> ChdBacking::copy_from_(
    ChdUnit pos,
    infra::ByteCount into_frame,
    std::span<std::byte> out
) {
    const HunkIndex hunk = geo_.hunk_of(pos);
    const infra::ByteCount base = infra::ByteCount{geo_.offset_in_hunk(pos)} + into_frame;

    if (prefetch_) {
        if (const std::span<const std::byte> resident = prefetch_->take(hunk); !resident.empty())
            return copy_range(resident, base, out);
    }
    const std::span<std::byte> own(hunk_buf_.get(), geo_.hunk_extent());
    if (hunk == hunk_memo_)
        return copy_range(own, base, out);

    sync_decompress_.add();
    if (prefetch_)
        prefetch_->note_miss();
    if (auto r = chd_->read_hunk(hunk, own); !r) {
        hunk_memo_ = HunkIndex::none();
        return std::unexpected(r.error());
    }
    hunk_memo_ = hunk;
    return copy_range(own, base, out);
}

Ex<void> ChdBacking::do_read_payload(
    Lba lba,
    const Track& t,
    std::uint32_t s_off,
    std::span<std::byte> out
) {
    const std::optional<ChdUnit> pos = chd_sector_pos(t, lba);
    if (!pos)
        return std::unexpected(lba.refusal(Errc::bad_format, ERR_SITE()));

    return copy_from_(*pos, infra::ByteCount{s_off}, out);
}

Ex<std::span<std::byte>> ChdBacking::read_subcode(
    Lba lba,
    const Track& t,
    std::span<std::byte> dst
) {
    const std::optional<ChdUnit> pos = chd_sector_pos(t, lba);
    if (!pos)
        return std::unexpected(lba.refusal(Errc::bad_format, ERR_SITE()));

    const std::span<std::byte> out = dst.first(kSubcodeBytes);
    if (auto r = copy_from_(*pos, infra::ByteCount{kRawFrameBytes}, out); !r)
        return std::unexpected(r.error());
    return out;
}

void ChdBacking::advise_first_window(IFile& primary) noexcept {
    const HunkCount depth = prefetch_depth_ != HunkCount{} ? prefetch_depth_ : kPrefetchMinHunks;
    (void)
        primary.advise(IFile::Access::WillNeed, proto::kFileStart, FileSize{geo_.extent_of(depth)});
}

}
