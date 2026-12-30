// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mirror_fill.h"

#include <algorithm>
#include <array>
#include <span>
#include <utility>

#include "infra/prelude.h"

namespace mister::app {

MirrorFill::MirrorFill(
    std::unique_ptr<svc::IMirrorSource> source,
    LoadWindow<seat_owner::Main> window
) noexcept
    : source_(std::move(source)),
      window_(std::move(window)) {}

Ex<MirrorFill> MirrorFill::open(
    std::unique_ptr<svc::IMirrorSource> source,
    const cores::DiskMirror& mirror,
    std::span<const cores::CoreWindowDecl> windows,
    const hal::FpgaAperture& aperture,
    const ILoadWindowMap<seat_owner::Main>& map
) {
    TASTY_SEAT_BODY(MirrorFill);
    if (!mirror.fits(windows))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    const auto fabric = mirror.at.address_in(windows, aperture.fabric_base);
    if (!fabric)
        return std::unexpected(fabric.error());
    const auto phys = aperture.physical_of(*fabric);
    if (!phys)
        return std::unexpected(phys.error());
    auto window = LoadWindow<seat_owner::Main>::open(
        map,
        aperture,
        *phys,
        mirror.room.file_word<std::size_t>()
    );
    if (!window)
        return std::unexpected(window.error());
    MirrorFill fill{std::move(source), std::move(*window)};
    if (const auto cleared = fill.clear_table_(); !cleared) {
        return std::unexpected(cleared.error());
    }

    fill.window_.handoff();
    return fill;
}

Ex<bool> MirrorFill::step() {
    TASTY_SEAT_BODY(MirrorFill);
    if (spent_)
        return true;
    const Ex<bool> copied = copy_piece_();
    if (copied && *copied)
        return false;
    spent_ = true;
    if (!copied) {
        table_ = {};
        return std::unexpected(copied.error());
    }
    return true;
}

void MirrorFill::seal() noexcept {
    TASTY_SEAT_BODY(MirrorFill);

    (void)window_.write(0, table_);
    window_.handoff();
}

Ex<bool> MirrorFill::copy_piece_() {
    if (source_ == nullptr)
        return false;
    auto next = source_->next();
    if (!next)
        return std::unexpected(next.error());
    if (!next->has_value())
        return false;
    const svc::MirrorPiece& piece = **next;
    const std::size_t at = (piece.at - proto::kFileStart).file_word<std::size_t>();
    const std::size_t held = at < table_.size() ? std::min(table_.size() - at, piece.bytes.size())
                                                : 0;
    if (held != 0)
        std::ranges::copy(piece.bytes.first(held), std::span(table_).subspan(at).begin());
    if (const std::span<const std::byte> body = piece.bytes.subspan(held); !body.empty()) {
        const auto wrote = window_.write(at + held, body);
        if (!wrote)
            return std::unexpected(wrote.error());
        if (*wrote != body.size())
            return std::unexpected(Error{Errc::short_write, ERR_SITE(), 0});
    }
    tally_.pieces.add();
    tally_.bytes = tally_.bytes + proto::FileSize::of(piece.bytes);
    return true;
}

Ex<void> MirrorFill::clear_table_() {
    static constexpr std::array<std::byte, svc::kMirrorTableBytes.file_word<std::size_t>()>
        kNoTracks{};
    const auto wrote = window_.write(0, kNoTracks);
    if (!wrote)
        return std::unexpected(wrote.error());
    return {};
}

}
