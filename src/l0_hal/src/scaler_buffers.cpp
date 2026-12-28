// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/scaler_buffers.h"

#include "hal/aperture_span.h"
#include "hal/board_regions.h"
#include "hal/fpga_memory.h"

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/error.h"
#include "infra/prelude.h"

#include <cstdint>
#include <cstring>

namespace mister::hal {

Ex<ScalerBuffers> ScalerBuffers::map(
    const FpgaAperture& aperture,
    const ApertureNodeDecl& node,
    const ApertureRegion& scaler_out
) {
    const auto span = span_of(aperture, scaler_out);
    if (!span)
        return std::unexpected(span.error());
    auto m = FpgaMemory::map_aperture(node, *span, os::MmioRegion::Access::ReadOnly);
    if (!m)
        return std::unexpected(m.error());
    return ScalerBuffers{std::move(*m)};
}

Ex<ScalerBuffers> ScalerBuffers::map(const NodeRegion& scaler_out) {
    auto m = FpgaMemory::map_own_node(scaler_out, os::MmioRegion::Access::ReadOnly);
    if (!m)
        return std::unexpected(m.error());
    return ScalerBuffers{std::move(*m)};
}

std::optional<Ex<ScalerBuffers>> ScalerBuffers::of_board(
    std::span<const RegionDecl> regions,
    const FpgaAperture& aperture,
    const ApertureNodeDecl& node
) {
    if (const auto in = BoardRegions::aperture_region(regions, RegionId::ScalerOut)) {
        return map(aperture, node, *in);
    }
    if (const auto own = BoardRegions::node_region(regions, RegionId::ScalerOut))
        return map(*own);
    return std::nullopt;
}

Ex<ScalerHeader> ScalerBuffers::header(std::size_t off) const {
    std::byte raw[ScalerHeader::kBytes]{};
    if (auto r = mem_.read_at(off, std::span<std::byte>(raw)); !r)
        return std::unexpected(r.error());
    return ScalerHeader::decode(std::span<const std::byte, ScalerHeader::kBytes>(raw));
}

Ex<void> ScalerBuffers::copy(std::size_t off, std::span<std::byte> dst) const {
    if (!span_fits(off, dst.size(), len()))
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), 0});
    if (dst.empty())
        return {};
    copy_wide(dst, mem_.lend(infra::ByteOffset{off}, infra::ByteCount{dst.size()}));
    return {};
}

namespace {

void copy_blocks(std::span<std::byte> dst, std::span<const std::byte> src) noexcept {
    if (src.size() > dst.size())
        fatal(Error{Errc::slot_range, ERR_SITE(), 0}, "hal::copy_wide past the destination span");
    std::byte* out = dst.data();
    const std::byte* in = src.data();
    std::size_t n = src.size();
    constexpr std::size_t kBlock = 128;
    constexpr std::uintptr_t kAlign = 8;
    const auto out_addr = reinterpret_cast<std::uintptr_t>(out);
    const auto in_addr = reinterpret_cast<std::uintptr_t>(in);

    if (((out_addr ^ in_addr) & (kAlign - 1)) == 0) {
        const std::size_t head = (kAlign - (out_addr & (kAlign - 1))) & (kAlign - 1);
        if (n >= head + kBlock) {
            std::memcpy(out, in, head);
            out += head;
            in += head;
            n -= head;
            std::size_t blocks = n / kBlock;
            n -= blocks * kBlock;
#if defined(__arm__) && defined(__ARM_FP)

            while (blocks-- != 0) {
                __asm__ volatile("vldmia %[s]!, {d0-d15}\n\t"
                                 "vstmia %[d]!, {d0-d15}\n\t"
                                 : [s] "+r"(in), [d] "+r"(out)
                                 :
                                 : "d0",
                                   "d1",
                                   "d2",
                                   "d3",
                                   "d4",
                                   "d5",
                                   "d6",
                                   "d7",
                                   "d8",
                                   "d9",
                                   "d10",
                                   "d11",
                                   "d12",
                                   "d13",
                                   "d14",
                                   "d15",
                                   "memory");
            }
#else
            std::memcpy(out, in, blocks * kBlock);
            out += blocks * kBlock;
            in += blocks * kBlock;
#endif
        }
    }
    std::memcpy(out, in, n);
}

}

void copy_wide(std::span<std::byte> dst, ApertureSpan src) noexcept {
    copy_blocks(dst, {src.base_, src.len_});
}

void copy_wide(ApertureSpan dst, std::span<const std::byte> src) noexcept {
    copy_blocks({dst.base_, dst.len_}, src);
}

}
