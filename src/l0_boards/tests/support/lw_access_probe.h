// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#if defined(__x86_64__) && defined(__linux__)
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#define TASTY_LW_ACCESS_PROBE 1

namespace mister::testing::lw_probe {

struct Access {
    std::uint32_t offset;
    bool write;
};

inline bool watching = false;
inline dev_t watched_dev = 0;
inline ino_t watched_ino = 0;

inline bool is_watched(int fd) noexcept {
    struct stat st{};
    return watching
        && fd >= 0
        && ::fstat(fd, &st) == 0
        && st.st_dev == watched_dev
        && st.st_ino == watched_ino;
}

inline bool armed = false;
inline char* base = nullptr;
inline std::size_t len = 0;
inline std::array<Access, 512> log{};
inline volatile sig_atomic_t count = 0;
inline volatile sig_atomic_t outside = 0;
inline struct sigaction old_segv{};
inline struct sigaction old_trap{};
constexpr long long kTrapFlag = 0x100;
constexpr long long kWriteFault = 0x2;

inline void on_segv(int, siginfo_t* si, void* ctx) {
    char* const a = static_cast<char*>(si->si_addr);
    if (base == nullptr || a < base || a >= base + len) {
        outside = outside + 1;
        (void)::sigaction(SIGSEGV, &old_segv, nullptr);
        return;
    }
    auto* uc = static_cast<ucontext_t*>(ctx);
    if (count < static_cast<sig_atomic_t>(log.size())) {
        log[static_cast<std::size_t>(count)] = {
            static_cast<std::uint32_t>(a - base),
            (uc->uc_mcontext.gregs[REG_ERR] & kWriteFault) != 0
        };
    }
    count = count + 1;
    (void)::mprotect(base, len, PROT_READ | PROT_WRITE);
    uc->uc_mcontext.gregs[REG_EFL] |= kTrapFlag;
}

inline void on_trap(int, siginfo_t*, void* ctx) {
    if (armed && base != nullptr)
        (void)::mprotect(base, len, PROT_NONE);
    static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs[REG_EFL] &= ~kTrapFlag;
}

struct Watch {
    explicit Watch(int fd) {
        struct stat st{};
        watching = ::fstat(fd, &st) == 0;
        watched_dev = st.st_dev;
        watched_ino = st.st_ino;
        armed = true;
        base = nullptr;
        len = 0;
        count = 0;
        outside = 0;
        struct sigaction sa{};
        sa.sa_flags = SA_SIGINFO;
        sa.sa_sigaction = on_segv;
        (void)::sigaction(SIGSEGV, &sa, &old_segv);
        sa.sa_sigaction = on_trap;
        (void)::sigaction(SIGTRAP, &sa, &old_trap);
    }

    ~Watch() {
        armed = false;
        if (base != nullptr)
            (void)::mprotect(base, len, PROT_READ | PROT_WRITE);
        watching = false;
        (void)::sigaction(SIGSEGV, &old_segv, nullptr);
        (void)::sigaction(SIGTRAP, &old_trap, nullptr);
    }

    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

    [[nodiscard]] int accesses() const { return count; }

    [[nodiscard]] int stores() const {
        int n = 0;
        for (int i = 0; i < count && i < static_cast<int>(log.size()); ++i)
            n += log[static_cast<std::size_t>(i)].write ? 1 : 0;
        return n;
    }

    [[nodiscard]] const Access& at(int i) const { return log[static_cast<std::size_t>(i)]; }

    [[nodiscard]] bool all_within(std::uint32_t lo, std::uint32_t hi) const {
        for (int i = 0; i < count && i < static_cast<int>(log.size()); ++i) {
            const auto o = log[static_cast<std::size_t>(i)].offset;
            if (o < lo || o >= hi)
                return false;
        }
        return outside == 0;
    }

    [[nodiscard]] int first_store() const {
        for (int i = 0; i < count && i < static_cast<int>(log.size()); ++i)
            if (log[static_cast<std::size_t>(i)].write)
                return i;
        return count;
    }

    [[nodiscard]] int first_at(std::uint32_t offset) const {
        for (int i = 0; i < count && i < static_cast<int>(log.size()); ++i)
            if (log[static_cast<std::size_t>(i)].offset == offset)
                return i;
        return count;
    }
};

}

extern "C" void* mmap(void* addr, size_t length, int prot, int flags, int fd, off_t offset) {
    auto* const p = reinterpret_cast<void*>(
        ::syscall(SYS_mmap, addr, length, prot, flags, fd, offset)
    );
    namespace w = mister::testing::lw_probe;
    if (p != MAP_FAILED && w::armed && w::is_watched(fd)) {
        w::base = static_cast<char*>(p);
        w::len = length;
        (void)::mprotect(p, length, PROT_NONE);
    }
    return p;
}

extern "C" int munmap(void* addr, size_t length) {
    namespace w = mister::testing::lw_probe;
    if (static_cast<char*>(addr) == w::base)
        w::base = nullptr;
    return static_cast<int>(::syscall(SYS_munmap, addr, length));
}
#endif
