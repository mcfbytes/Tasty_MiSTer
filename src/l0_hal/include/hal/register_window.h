// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "infra/error.h"
#include "hal/lw_view_keep.h"
#include "hal/axi.h"
#include "hal/phys_region.h"
#include "hal/reg_access.h"
#include "hal/reg_block.h"
#include "hal/reg_lend.h"
#include "hal/reg_word.h"
#include "hal/types.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::hal {

class LwSysWindow;

template <class Layout>
class RegisterWindow {
    TASTY_SEAT_EXEMPT(const_shared);

public:
    using Reg = typename Layout::Reg;

    static RegisterWindow borrow(volatile void* base, std::size_t len) {
        if (base == nullptr || len < Layout::kSize) {
            fatal(
                Error{Errc::mmap_failed, ERR_SITE(), static_cast<std::uint32_t>(len)},
                "RegisterWindow::borrow"
            );
        }
        return RegisterWindow(base);
    }

    RegisterWindow(RegisterWindow&& o) noexcept
        : pages_(std::move(o.pages_)),
          kept_(std::move(o.kept_)),
          base_(std::exchange(o.base_, nullptr)) {}

    RegisterWindow& operator=(RegisterWindow&& o) noexcept {
        if (this != &o) {
            pages_ = std::move(o.pages_);
            kept_ = std::move(o.kept_);
            base_ = std::exchange(o.base_, nullptr);
        }
        return *this;
    }

    RegisterWindow(const RegisterWindow&) = delete;
    RegisterWindow& operator=(const RegisterWindow&) = delete;
    ~RegisterWindow() = default;

    [[nodiscard]] RegWord read(Reg r) const
        requires(readable(Layout::kAccess))
    {
        return RegWord{detail::regs_read(base_, offset_of(r))};
    }

    void write(Reg r, RegWord w) const
        requires(writable(Layout::kAccess))
    {
        w.emit([this, r](std::uint32_t bits) { detail::regs_write(base_, offset_of(r), bits); });
    }

    class Transaction {
    public:
        explicit Transaction(const RegisterWindow& w) {
            (void)w;
            detail::regs_fence();
        }

        explicit Transaction(const RegisterWindow&&) = delete;

        ~Transaction() { detail::regs_fence(); }

        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;
    };

private:
    friend class LwSysWindow;

    [[nodiscard]] static Ex<RegisterWindow> map(PhysRegion lw_window, LwOffset lw_offset) {
        auto m = detail::map_lw_registers(lw_window, lw_offset, LwExtent::of_layout<Layout>());
        if (!m)
            return std::unexpected(m.error());
        return RegisterWindow(std::move(m->pages), m->lead);
    }

    [[nodiscard]] static RegisterWindow kept(reg::Block lease, KeptView view) {
        RegisterWindow w = borrow(std::move(lease));
        w.kept_ = std::move(view);
        return w;
    }

    RegisterWindow() = default;

    RegisterWindow(os::MmioRegion pages, std::size_t lead)
        : pages_(std::move(pages)),
          base_(detail::regs_advance(pages_->base(), lead)) {}

    explicit RegisterWindow(volatile void* base) : base_(base) {}

    static_assert(Layout::kSize >= 4, "a register window holds at least one dword");

    std::size_t offset_of(Reg r) const {
        const auto off = static_cast<std::uint32_t>(r);
        if (base_ == nullptr) {
            fatal(Error{Errc::mmap_failed, ERR_SITE(), off}, "RegisterWindow: unmapped");
        }

        const auto byte_off = static_cast<std::size_t>(off);
        if ((off & reg::Block::kWordAlignMask) != 0u
            || !span_fits(byte_off, sizeof(std::uint32_t), Layout::kSize)) {
            fatal(Error{Errc::slot_range, ERR_SITE(), off}, "RegisterWindow: offset");
        }
        return byte_off;
    }

public:
    static RegisterWindow borrow(reg::Block lease) { return borrow(lease.base_, lease.len_); }

    [[nodiscard]] reg::Lend lend() const noexcept {
        if (base_ == nullptr)
            return reg::Lend{};
        return reg::Lend(static_cast<volatile std::byte*>(base_), Layout::kSize);
    }

private:
    std::optional<os::MmioRegion> pages_;
    KeptView kept_{};
    volatile void* base_ = nullptr;
};

}
