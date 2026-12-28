// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/axi.h"

#include "uio_node.h"

#include "hal/aperture_span.h"
#include "hal/fact_field.h"
#include "hal/fpga_memory.h"
#include "hal/phys_region.h"
#include "os/map_length.h"
#include "os/path_buf.h"
#include "os/small_file.h"
#include "os/uio_handle.h"

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/byte_view.h"
#include "infra/parse_int.h"
#include "infra/persist.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>

namespace mister::hal {

namespace detail {
namespace {

std::size_t page_size() noexcept {

    static const std::size_t sz TASTY_PERSIST(proc, axi_page_size) = [] {
        const long v = ::sysconf(_SC_PAGESIZE);
        return v > 0 ? static_cast<std::size_t>(v) : std::size_t{4096};
    }();
    return sz;
}

}

[[nodiscard]] Ex<MappedRegs> map_registers(os::PhysAddr phys, std::size_t len) {
    if (len == 0) {
        return std::unexpected(phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }

    const std::size_t page = page_size();
    const os::PageLead at = phys.page_lead(page);

    auto pages = os::MmioRegion::map(at.page, at.lead + len, os::MmioRegion::Attr::Device);
    if (!pages)
        return std::unexpected(pages.error());
    return MappedRegs{std::move(*pages), at.lead};
}

[[nodiscard]] Ex<MappedRegs> map_lw_registers(PhysRegion lw, LwOffset off, LwExtent len) {

    if (lw.len == 0)
        return std::unexpected(off.refusal(Errc::dt_missing, ERR_SITE()));

    const std::optional<LwExtent> window = LwExtent::of_length(os::MapLength{lw.len});
    if (!window || !off.fits(*window, len)) {
        return std::unexpected(off.refusal(Errc::bad_format, ERR_SITE()));
    }
    if (!off.dword_aligned())
        return std::unexpected(off.refusal(Errc::bad_format, ERR_SITE()));
    return map_registers(off.address_in(lw.phys), len.map_length().bytes());
}

[[nodiscard]] Ex<MappedRegs> map_named(
    std::string_view uio_name,
    os::PhysAddr phys,
    std::size_t len
) {
    if (len == 0) {
        return std::unexpected(phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }

    if (auto via_node = map_node(uio_name, os::MapLength{len}))
        return via_node;

    auto via_dev_mem = map_registers(phys, len);
    if (!via_dev_mem)
        return std::unexpected(via_dev_mem.error());
    via_dev_mem->via_uio = false;
    return via_dev_mem;
}

[[nodiscard]] Ex<MappedRegs> map_node(std::string_view uio_name, os::MapLength len) {
    if (len.empty() || uio_name.empty())
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    const auto idx = os::find_uio_node(uio_name);
    if (!idx)
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    const auto fd = detail::open_uio_node(*idx);
    if (!fd)
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 1});

    auto pages = os::MmioRegion::map_uio(
        fd->get(),
        os::MmioRegion::UioMapIndex{0},
        len,
        os::MmioRegion::Access::ReadWrite
    );
    if (!pages)
        return std::unexpected(pages.error());
    return MappedRegs{std::move(*pages), 0, true};
}

std::uint32_t regs_read(const volatile void* base, std::size_t byte_off) {
    return *reinterpret_cast<const volatile std::uint32_t*>(
        reinterpret_cast<const volatile std::byte*>(base) + byte_off
    );
}

void regs_write(volatile void* base, std::size_t byte_off, std::uint32_t v) {
    *reinterpret_cast<volatile std::uint32_t*>(
        reinterpret_cast<volatile std::byte*>(base) + byte_off
    ) = v;
}

std::uint32_t regs_read(const volatile void* base, infra::ByteOffset at) {
    return *reinterpret_cast<const volatile std::uint32_t*>(
        at.in(static_cast<const volatile std::byte*>(base))
    );
}

void regs_write(volatile void* base, infra::ByteOffset at, std::uint32_t v) {
    *reinterpret_cast<volatile std::uint32_t*>(at.in(static_cast<volatile std::byte*>(base))) = v;
}

void regs_write(volatile void* base, infra::ByteOffset at, RegWord word) {
    word.store_to(
        reinterpret_cast<volatile std::uint32_t*>(at.in(static_cast<volatile std::byte*>(base)))
    );
}

void regs_write64(volatile void* base, infra::ByteOffset at, std::uint64_t v) {
    auto* cell = reinterpret_cast<volatile std::uint64_t*>(
        at.in(static_cast<volatile std::byte*>(base))
    );

    if ((reinterpret_cast<std::uintptr_t>(cell) & (alignof(std::uint64_t) - 1u)) != 0u) {
        fatal(
            (at - infra::ByteOffset{}).refusal(Errc::contract, ERR_SITE()),
            "regs_write64: unaligned OCRAM store"
        );
    }
#if defined(__arm__)

    __asm__ volatile("strd %Q0, %R0, [%1]" : : "r"(v), "r"(cell) : "memory");
#else
    *cell = v;
#endif
}

void regs_fence() noexcept {
    std::atomic_thread_fence(std::memory_order_seq_cst);
}

}

namespace {

std::byte* bytes_of(const os::MmioRegion& m) noexcept {
    return reinterpret_cast<std::byte*>(const_cast<void*>(m.base()));
}

bool is_word_aligned(const std::byte* p) noexcept {
    return (reinterpret_cast<std::uintptr_t>(p) & 3u) == 0u;
}

}

std::optional<ApertureNode> resolve_aperture(
    const char* sysfs_root,
    const ApertureNodeDecl& node,
    const PhysRegion& r
) noexcept {
    if (r.len == 0)
        return std::nullopt;
    if (node.uio_name.empty())
        return std::nullopt;

    const auto idx = os::find_uio_node_under(sysfs_root, node.uio_name);
    if (!idx)
        return std::nullopt;

    const auto addr = detail::uio_map_attr<std::uint32_t>(sysfs_root, *idx, "addr");
    const auto size = detail::uio_map_attr<std::uint32_t>(sysfs_root, *idx, "size");
    if (!addr || !size)
        return std::nullopt;

    if (os::PhysAddr{*addr} != node.base)
        return std::nullopt;
    const std::uint64_t off = r.phys.offset_from(node.base);
    if (!span_fits<std::uint64_t>(off, r.len, *size))
        return std::nullopt;

    return ApertureNode{.minor = *idx, .base = os::PhysAddr{*addr}, .size = *size};
}

Ex<FpgaMemory> FpgaMemory::map_aperture(
    const ApertureNodeDecl& node,
    const ApertureRegion& r,
    os::MmioRegion::Access access
) {

    const Ex<os::MmioRegion::Attr> kind = node.map.resolve(
        ERR_SITE(),
        fact_ordinal(FactField::MemoryApertureMap)
    );
    if (!kind)
        return std::unexpected(kind.error());
    if (*kind != os::MmioRegion::Attr::UncachedNormal) {
        return std::unexpected(
            Error{Errc::unimplemented, ERR_SITE(), fact_ordinal(FactField::MemoryApertureMap)}
        );
    }
    if (const auto found = resolve_aperture(os::kUioClassRoot, node, r.region())) {
        if (const auto fd = detail::open_uio_node(found->minor)) {

            if (auto mem = map_uio(fd->get(), found->base, r, access))
                return mem;
        }
    }

    return map(r, access);
}

std::optional<ApertureNode> resolve_node(const char* sysfs_root, const NodeRegion& r) noexcept {
    if (r.region().len == 0 || r.uio_name().empty())
        return std::nullopt;
    const auto idx = os::find_uio_node_under(sysfs_root, r.uio_name());
    if (!idx)
        return std::nullopt;
    const auto addr = detail::uio_map_attr<std::uint32_t>(sysfs_root, *idx, "addr");
    const auto size = detail::uio_map_attr<std::uint32_t>(sysfs_root, *idx, "size");
    if (!addr || !size)
        return std::nullopt;
    if (os::PhysAddr{*addr} != r.region().phys || *size < r.region().len)
        return std::nullopt;
    return ApertureNode{.minor = *idx, .base = os::PhysAddr{*addr}, .size = *size};
}

Ex<FpgaMemory> FpgaMemory::map_window(
    const ApertureNodeDecl& node,
    const ApertureRegion& r,
    os::MmioRegion::Access access
) {
    if (node.dev_mem == DevMem::Renounced)
        return map_aperture(node, r, access);
    return map(r, access);
}

Ex<FpgaMemory> FpgaMemory::map(const ApertureRegion& r, os::MmioRegion::Access access) {
    return map_phys(r.region(), access);
}

Ex<FpgaMemory> FpgaMemory::map(const HpsDdrRegion& r, os::MmioRegion::Access access) {
    return map_phys(r.region(), access);
}

Ex<FpgaMemory> FpgaMemory::map_phys(PhysRegion r, os::MmioRegion::Access access) {
    if (r.len == 0) {
        return std::unexpected(r.phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }

    auto pages = os::MmioRegion::map(r.phys, r.len, os::MmioRegion::Attr::UncachedNormal, access);
    if (!pages)
        return std::unexpected(pages.error());

    FpgaMemory mem;
    mem.region_ = r;
    mem.map_ = std::move(*pages);
    mem.base_ = bytes_of(*mem.map_);
    mem.access_ = access;
    return mem;
}

static_assert(os::MapLength{regions::kVideoFb.len}.less(kFramebufferHeader).has_value());

std::optional<FbdevPlacement> place_on_fbdev(
    const FbdevProbe& probe,
    const PhysRegion& r
) noexcept {
    if (!probe.drains || !probe.window)
        return std::nullopt;
    return FbdevPlacement::of(r, *probe.window);
}

Ex<FpgaMemory> FpgaMemory::map_fbdev(os::Framebuffer fb, const FbdevPlacement& at) {
    auto pages = os::MmioRegion::map_fd(fb.fd(), os::MmioRegion::MapOffset{}, at.len());
    if (!pages)
        return std::unexpected(pages.error());

    FpgaMemory mem;
    mem.region_ = at.region();
    mem.map_ = std::move(*pages);
    mem.base_ = bytes_of(*mem.map_);
    mem.lead_ = kFramebufferHeader;
    mem.mapping_ = Mapping::Fbdev;
    mem.fb_.emplace(std::move(fb));
    return mem;
}

Ex<FpgaMemory> FpgaMemory::map_scanout(
    const ApertureNodeDecl& node,
    const ApertureRegion& r,
    const char* fb_node
) {
    std::optional<os::Framebuffer> drain;
    if (fb_node != nullptr) {
        os::Framebuffer fb = os::Framebuffer::adopt(UniqueFd{::open(fb_node, O_RDWR | O_CLOEXEC)});
        if (fb.valid()) {
            const FbdevProbe probe{.window = fb.window(), .drains = fb.flush()};
            if (const auto at = place_on_fbdev(probe, r.region())) {
                if (auto mem = map_fbdev(std::move(fb), *at))
                    return mem;
            } else if (probe.drains) {
                drain.emplace(std::move(fb));
            }
        }
    }

    auto mem = map_aperture(node, r, os::MmioRegion::Access::ReadWrite);
    if (mem && drain)
        mem->fb_.emplace(std::move(*drain));
    return mem;
}

namespace {

struct UioMapping {
    os::MmioRegion pages;
    std::size_t lead = 0;
};

[[nodiscard]] Ex<UioMapping> map_uio_pages(
    int fd,
    os::PhysAddr node_base,
    PhysRegion r,
    os::MmioRegion::Access access
) {
    if (r.len == 0) {
        return std::unexpected(r.phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }
    if (r.phys < node_base) {

        return std::unexpected(r.phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }

    const std::uint64_t gap = r.phys.offset_from(node_base);
    if (gap > std::uint64_t{static_cast<std::size_t>(-1) - r.len}) {
        return std::unexpected(r.phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }
    const auto lead = static_cast<std::size_t>(gap);

    auto pages = os::MmioRegion::map_uio(
        fd,
        os::MmioRegion::UioMapIndex{0},
        os::MapLength{lead + r.len},
        access
    );
    if (!pages)
        return std::unexpected(pages.error());
    return UioMapping{std::move(*pages), lead};
}

}

Ex<FpgaMemory> FpgaMemory::map_uio(
    int fd,
    os::PhysAddr node_base,
    const ApertureRegion& r,
    os::MmioRegion::Access access
) {
    auto m = map_uio_pages(fd, node_base, r.region(), access);
    if (!m)
        return std::unexpected(m.error());
    std::byte* const base = bytes_of(m->pages) + m->lead;
    return over_uio_(r.region(), std::move(m->pages), base, access);
}

FpgaMemory FpgaMemory::over_uio_(
    PhysRegion r,
    os::MmioRegion pages,
    std::byte* base,
    os::MmioRegion::Access access
) noexcept {
    FpgaMemory mem;
    mem.region_ = r;
    mem.map_ = std::move(pages);
    mem.base_ = base;
    mem.mapping_ = Mapping::Uio;
    mem.access_ = access;
    return mem;
}

Ex<FpgaMemory> FpgaMemory::map_own_node(const NodeRegion& r, os::MmioRegion::Access access) {
    const auto found = resolve_node(os::kUioClassRoot, r);
    if (!found)
        return std::unexpected(r.region().phys.refusal(Errc::not_found, ERR_SITE()));
    const auto fd = detail::open_uio_node(found->minor);
    if (!fd)
        return std::unexpected(r.region().phys.refusal(Errc::not_found, ERR_SITE()));
    auto m = map_uio_pages(fd->get(), found->base, r.region(), access);
    if (!m)
        return std::unexpected(m.error());
    std::byte* const base = bytes_of(m->pages) + m->lead;
    return over_uio_(r.region(), std::move(m->pages), base, access);
}

FpgaMemory::FpgaMemory(FpgaMemory&& o) noexcept
    : region_(o.region_),
      map_(std::move(o.map_)),
      base_(o.base_),
      lead_(o.lead_),
      mapping_(o.mapping_),
      access_(o.access_),
      fb_(std::move(o.fb_)) {
    o.region_ = PhysRegion{};
    o.base_ = nullptr;
    o.lead_ = os::MapLength{};
    o.mapping_ = Mapping::DevMem;
    o.access_ = os::MmioRegion::Access::ReadWrite;
    o.fb_.reset();
}

FpgaMemory& FpgaMemory::operator=(FpgaMemory&& o) noexcept {
    if (this != &o) {
        region_ = o.region_;
        map_ = std::move(o.map_);
        base_ = o.base_;
        lead_ = o.lead_;
        mapping_ = o.mapping_;
        access_ = o.access_;
        fb_ = std::move(o.fb_);
        o.region_ = PhysRegion{};
        o.base_ = nullptr;
        o.lead_ = os::MapLength{};
        o.mapping_ = Mapping::DevMem;
        o.access_ = os::MmioRegion::Access::ReadWrite;
        o.fb_.reset();
    }
    return *this;
}

FpgaMemory FpgaMemory::borrow(std::span<std::byte> backing, PhysRegion r) {
    if (backing.size() < r.len || !is_word_aligned(backing.data())) {
        fatal(
            Error{Errc::mmap_failed, ERR_SITE(), static_cast<std::uint32_t>(backing.size())},
            "FpgaMemory::borrow"
        );
    }
    FpgaMemory mem;
    mem.region_ = r;
    mem.base_ = backing.data();
    return mem;
}

std::byte* FpgaMemory::bounded_(infra::ByteOffset at, infra::ByteCount n) const {
    if (base_ == nullptr) {
        fatal(region_.phys.refusal(Errc::mmap_failed, ERR_SITE()), "FpgaMemory: unmapped");
    }
    const std::optional<os::MapLength> in = os::MapLength{at.bytes()}.less(lead_);
    if (!infra::affine::fits(at, n, infra::ByteCount{region_.len}) || !in) {
        fatal(
            (at - infra::ByteOffset{}).refusal(Errc::slot_range, ERR_SITE()),
            "FpgaMemory: out of range"
        );
    }
    return in->into(base_);
}

std::span<std::byte> FpgaMemory::view(std::size_t off, std::size_t len) {
    return {bounded_(infra::ByteOffset{off}, infra::ByteCount{len}), len};
}

ApertureSpan FpgaMemory::lend(infra::ByteOffset at, infra::ByteCount n) const {
    return ApertureSpan{bounded_(at, n), n.size()};
}

ApertureSpan ApertureSpan::sub(infra::ByteOffset at) const {
    if (at.bytes() > len_) {
        fatal(
            infra::ByteCount{at.bytes()}.refusal(Errc::slot_range, ERR_SITE()),
            "ApertureSpan::sub past the end"
        );
    }
    return ApertureSpan{at.in(base_), len_ - at.bytes()};
}

Ex<std::size_t> FpgaMemory::write_at(std::size_t off, std::span<const std::byte> src) {
    if (base_ == nullptr) {
        return std::unexpected(region_.phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }
    const std::optional<os::MapLength> in = os::MapLength{off}.less(lead_);
    if (!span_fits(off, src.size(), region_.len) || !in) {
        return std::unexpected(
            Error{Errc::slot_range, ERR_SITE(), static_cast<std::uint32_t>(off)}
        );
    }
    if (!src.empty())
        std::memcpy(in->into(base_), src.data(), src.size());

    std::atomic_thread_fence(std::memory_order_release);
    return src.size();
}

Ex<std::size_t> FpgaMemory::read_at(std::size_t off, std::span<std::byte> dst) const {
    if (base_ == nullptr) {
        return std::unexpected(region_.phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }
    const std::optional<os::MapLength> in = os::MapLength{off}.less(lead_);
    if (!span_fits(off, dst.size(), region_.len) || !in) {
        return std::unexpected(
            Error{Errc::slot_range, ERR_SITE(), static_cast<std::uint32_t>(off)}
        );
    }

    std::atomic_thread_fence(std::memory_order_acquire);
    if (!dst.empty())
        std::memcpy(dst.data(), in->into(base_), dst.size());
    return dst.size();
}

void FpgaMemory::fill(infra::ByteOffset at, infra::ByteCount n, std::byte v) {
    std::byte* const dst = bounded_(at, n);
    if (!n.empty())
        std::memset(dst, std::to_integer<int>(v), n.size());
}

Ex<std::size_t> FpgaMemory::write_lanes(
    infra::ByteOffset at,
    std::span<const std::byte> src,
    std::size_t stride
) {
    constexpr std::size_t kUnit = HalfwordOffset::kHalfwordBytes;
    const std::size_t units = src.size() / kUnit;
    if (stride == 0)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    if (units == 0)
        return std::size_t{0};
    if (base_ == nullptr) {
        return std::unexpected(region_.phys.refusal(Errc::mmap_failed, ERR_SITE()));
    }

    const std::size_t len = kUnit * stride * (units - 1) + kUnit;
    const std::optional<os::MapLength> in = os::MapLength{at.bytes()}.less(lead_);
    if (!span_fits(at.bytes(), len, region_.len) || !in) {
        return std::unexpected(infra::ByteCount{at.bytes()}.refusal(Errc::slot_range, ERR_SITE()));
    }
    std::byte* const dst = in->into(base_);
    for (std::size_t i = 0; i < units; ++i)
        std::memcpy(dst + i * kUnit * stride, src.data() + i * kUnit, kUnit);
    publish();
    return units * kUnit;
}

void FpgaMemory::publish() noexcept {
    std::atomic_thread_fence(std::memory_order_release);
}

bool FpgaMemory::scanout_handoff() noexcept {
    handoff();

    return !fb_ || fb_->flush();
}

void FpgaMemory::handoff() noexcept {
#if defined(__arm__) || defined(__aarch64__)
    __asm__ volatile("dsb sy" ::: "memory");
#else
    std::atomic_thread_fence(std::memory_order_seq_cst);
#endif
}

namespace {

template <class Offset>
std::byte* handshake_cell(
    std::byte* base,
    const PhysRegion& r,
    os::MapLength lead,
    Offset at,
    const char* verb
) {
    const bool fits = base != nullptr && at.fits_in(r.len);
    const std::optional<os::MapLength> in = fits ? at.byte_offset().less(lead) : std::nullopt;
    if (!in)
        fatal(at.refusal(Errc::slot_range, ERR_SITE()), verb);
    return in->into(base);
}

template <class T>
void store_released(std::byte* cell, T v) noexcept {
    auto* p = reinterpret_cast<volatile T*>(cell);
    std::atomic_thread_fence(std::memory_order_release);
    *p = v;
}

template <class T>
T load_acquired(const std::byte* cell) noexcept {
    const auto* p = reinterpret_cast<const volatile T*>(cell);
    const T v = *p;
    std::atomic_thread_fence(std::memory_order_acquire);
    return v;
}

}

void FpgaMemory::store_release(WordOffset at, std::uint32_t v) {
    store_released(handshake_cell(base_, region_, lead_, at, "FpgaMemory::store_release"), v);
}

std::uint32_t FpgaMemory::load_acquire(WordOffset at) const {
    return load_acquired<std::uint32_t>(
        handshake_cell(base_, region_, lead_, at, "FpgaMemory::load_acquire")
    );
}

void FpgaMemory::store_release(HalfwordOffset at, std::uint16_t v) {
    store_released(handshake_cell(base_, region_, lead_, at, "FpgaMemory::store_release"), v);
}

}
