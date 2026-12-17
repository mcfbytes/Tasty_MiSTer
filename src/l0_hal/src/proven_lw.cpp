// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/proven_lw.h"

#include "uio_node.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "hal/board_profile.h"
#include "hal/reg_block.h"
#include "hal/window_decl.h"
#include "infra/prelude.h"
#include "os/map_length.h"
#include "os/uio_handle.h"

namespace mister::hal {

reg::Block ProvenLw::block() const noexcept {

    return reg::Block::of(pages_, at_.lead().map_length()).first(len_.map_length());
}

reg::Lend ProvenLw::origin_lend() const noexcept {
    return reg::Block::lend_of(pages_, os::MapLength{});
}

os::MapLength ProvenLw::mapped() const noexcept {
    return pages_.extent();
}

Ex<reg::Block> ProvenLw::view_at(LwOffset off, LwExtent len) const noexcept {
    const std::optional<LwExtent> extent = LwExtent::of_length(mapped());

    if (!extent || !off.dword_aligned() || !off.fits(*extent, len)) {
        return std::unexpected(off.refusal(Errc::bad_format, ERR_SITE()));
    }
    return reg::Block::of(pages_, off.lead().map_length()).first(len.map_length());
}

Ex<ProvenLw> ProvenLw::over_fd(
    const FabricReachable& proof,
    int fd,
    PhysRegion lw_window,
    LwOffset at,
    LwExtent len,
    Span span
) {
    static_cast<void>(proof);

    const std::optional<LwExtent> window = LwExtent::of_length(os::MapLength{lw_window.len});
    if (!window || !at.fits(*window, len) || !at.dword_aligned()) {
        return std::unexpected(at.refusal(Errc::bad_format, ERR_SITE()));
    }
    const os::MapLength mapped = span == Span::Window ? window->map_length()
                                                      : at.lead().map_length() + len.map_length();
    auto pages = os::MmioRegion::map_uio(
        fd,
        os::MmioRegion::UioMapIndex{0},
        mapped,
        os::MmioRegion::Access::ReadWrite
    );
    if (!pages)
        return std::unexpected(pages.error());
    return ProvenLw{std::move(*pages), at, len};
}

[[nodiscard]] Ex<ProvenLwNode> resolve_proven_lw(const char* sysfs_root, const BoardProfile& row) {
    const auto lw = std::ranges::find(row.windows, row.lw_window, &WindowDecl::id);
    if (row.access != FabricAccess::Proven || lw == row.windows.end()) {
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    }
    const WindowDecl& decl = *lw;
    const auto idx = os::find_uio_node_under(sysfs_root, decl.uio_name);
    if (!idx)
        return std::unexpected(decl.region.phys.refusal(Errc::dt_missing, ERR_SITE()));
    const auto addr = detail::uio_map_attr<std::uint32_t>(sysfs_root, *idx, "addr");
    const auto size = detail::uio_map_attr<std::uint32_t>(sysfs_root, *idx, "size");
    if (!addr || !size) {
        return std::unexpected(decl.region.phys.refusal(Errc::dt_missing, ERR_SITE()));
    }

    if (os::PhysAddr{*addr} != decl.region.phys || std::size_t{*size} != decl.region.len) {
        return std::unexpected(decl.region.phys.refusal(Errc::bad_format, ERR_SITE()));
    }
    return ProvenLwNode{.minor = *idx, .window = decl.region};
}

[[nodiscard]] Ex<ProvenLw> map_proven_lw(
    const BoardProfile& row,
    const FabricReachable& proof,
    LwOffset at,
    LwExtent len,
    ProvenLw::Span span
) {
    const Ex<ProvenLwNode> node = resolve_proven_lw(os::kUioClassRoot, row);
    if (!node)
        return std::unexpected(node.error());
    const auto fd = detail::open_uio_node(node->minor);
    if (!fd)
        return std::unexpected(node->window.phys.refusal(Errc::uio_open, ERR_SITE()));

    return ProvenLw::over_fd(proof, fd->get(), node->window, at, len, span);
}

}
