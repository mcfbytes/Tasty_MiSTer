// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/mman.h>
#include <unistd.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "boards/agilex5/agilex5_shell.h"
#include "hal/types.h"
#include "infra/unique_fd.h"

namespace mister::testing {

class ShellNode {
public:
    using Words = boards::agilex5::ShellWords;
    using Map = boards::agilex5::ShellMap;
    static constexpr std::size_t kLen = 0x20'0000;
    static constexpr std::uint32_t kUntouched = 0x5A5A'5A5Au;
    static constexpr std::uint32_t kVersion = 2;

    explicit ShellNode(std::uint64_t hz, Map map = boards::agilex5::kShellMaps[0])
        : fd(::memfd_create("tasty_lw_shell", 0)),
          hz_(hz),
          map_(map) {
        void* p = MAP_FAILED;
        if (fd.get() >= 0 && ::ftruncate(fd.get(), static_cast<off_t>(kLen)) == 0)
            p = ::mmap(nullptr, kLen, PROT_READ | PROT_WRITE, MAP_SHARED, fd.get(), 0);
        if (p == MAP_FAILED) {
            std::perror("shell_node: the memfd LW node");
            std::abort();
        }
        words_ = static_cast<std::uint32_t*>(p);
        for (std::size_t i = 0; i < kLen / sizeof(std::uint32_t); ++i)
            words_[i] = kUntouched;
        set_at(boards::agilex5::kMagicAt, Words::kMagic.bits());
        set_gen(map.gen.v);
        set(map.caps, 0u);
        set(map.stat, Words::kStatDdrIdle.bits());
        set(map.ticks, 0u);
        set(map.pair_stat, 0u);
        set(map.pair_magic, Words::kPairMagicHigh.bits() | 1u);
    }

    ~ShellNode() { (void)::munmap(words_, kLen); }

    ShellNode(const ShellNode&) = delete;
    ShellNode& operator=(const ShellNode&) = delete;

    [[nodiscard]] std::uint32_t at(hal::LwOffset in_page) const noexcept {
        return words_[(boards::agilex5::kShellBase.v + in_page.v) / 4u];
    }

    void set(hal::LwOffset in_page, std::uint32_t v) noexcept {
        words_[(boards::agilex5::kShellBase.v + in_page.v) / 4u] = v;
    }

    void set_at(hal::LwOffset in_page, std::uint32_t v) noexcept { set(in_page, v); }

    [[nodiscard]] std::uint32_t lw(hal::LwOffset o) const noexcept { return words_[o.v / 4u]; }

    void set_lw(hal::LwOffset o, std::uint32_t v) noexcept { words_[o.v / 4u] = v; }

    void set_gen(std::uint32_t gen) noexcept {
        set(boards::agilex5::kGenAt, Words::kGen.set(kVersion, {gen}));
    }

    void running() noexcept {
        set(map_.ddr_ctrl, Words::kRun.bits());
        set(map_.stat, at(map_.stat) & ~Words::kStatDdrIdle.bits());
    }

    [[nodiscard]] bool run_set() const noexcept { return at(map_.ddr_ctrl) == Words::kRun.bits(); }

    [[nodiscard]] bool released() const noexcept {
        return (at(map_.stat) & Words::kStatReleased.bits()) != 0u;
    }

    [[nodiscard]] bool release_stored() const noexcept {
        return at(map_.fabric_ctrl) == Words::kRelease.bits();
    }

    [[nodiscard]] bool scanout_cap() const noexcept { return at(map_.caps) != 0u; }

    void with_scanout() noexcept { set(map_.caps, Words::kCapHdmi.bits()); }

    void poll(std::chrono::microseconds d) noexcept {
        elapsed_us_ += static_cast<std::uint64_t>(d.count());
        set(map_.ticks, static_cast<std::uint32_t>(hz_ * elapsed_us_ / 1'000'000u));
        if (release_stored() && !never_release)
            set(map_.stat, at(map_.stat) | Words::kStatReleased.bits());
        settle();
        if (at(map_.ddr_ctrl) == Words::kStop.bits()
            && !never_idle
            && ++stop_polls_ >= polls_to_idle)
            set(map_.stat, at(map_.stat) | Words::kStatDdrIdle.bits());
    }

    void settle() noexcept {
        if (run_set()) {
            set(map_.stat, at(map_.stat) & ~Words::kStatDdrIdle.bits());
            stop_polls_ = 0;
        }
    }

    infra::UniqueFd fd;
    unsigned polls_to_idle = 1;
    bool never_idle = false;
    bool never_release = false;

private:
    std::uint32_t* words_ = nullptr;
    std::uint64_t hz_;
    Map map_;
    std::uint64_t elapsed_us_ = 0;
    unsigned stop_polls_ = 0;
};

}
