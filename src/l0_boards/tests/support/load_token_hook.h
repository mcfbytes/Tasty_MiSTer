// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

namespace mister::testing::token_hook {

inline ino_t trigger_ino = 0;
inline dev_t trigger_dev = 0;
inline std::string token_path;
inline std::string nonce = "0123456789abcdef";
inline std::uint64_t count = 0;
inline std::uint64_t step = 1;

inline void publish() {
    FILE* f = std::fopen(token_path.c_str(), "wb");
    if (f == nullptr)
        return;
    std::fprintf(f, "%s-%llu\n", nonce.c_str(), static_cast<unsigned long long>(count));
    std::fclose(f);
}

inline void arm(const std::string& trigger, const std::string& token, std::uint64_t start) {
    struct stat st{};
    trigger_ino = ::stat(trigger.c_str(), &st) == 0 ? st.st_ino : 0;
    trigger_dev = st.st_dev;
    token_path = token;
    count = start;
    step = 1;
    publish();
}

inline void disarm() {
    trigger_ino = 0;
}

enum class EnteringWrite : std::uint8_t { Pass, NoSpace, Garble };
inline EnteringWrite entering = EnteringWrite::Pass;

inline bool is_entering(int fd) {
    std::array<char, 64> link{};
    std::array<char, 4096> target{};
    std::snprintf(link.data(), link.size(), "/proc/self/fd/%d", fd);
    const ssize_t n = ::readlink(link.data(), target.data(), target.size() - 1);
    constexpr std::string_view kTail = ".entering";
    const std::string_view name(target.data(), n > 0 ? static_cast<std::size_t>(n) : 0u);
    return name.size() > kTail.size() && name.substr(name.size() - kTail.size()) == kTail;
}

}

extern "C" ssize_t write(int fd, const void* buf, size_t n) {
    namespace h = mister::testing::token_hook;
    if (h::entering != h::EnteringWrite::Pass && h::is_entering(fd)) {
        const h::EnteringWrite how = std::exchange(h::entering, h::EnteringWrite::Pass);
        if (how == h::EnteringWrite::NoSpace) {
            errno = ENOSPC;
            return -1;
        }
        const std::string garbled(n, 'x');
        return static_cast<ssize_t>(::syscall(SYS_write, fd, garbled.data(), n));
    }
    const auto r = static_cast<ssize_t>(::syscall(SYS_write, fd, buf, n));
    struct stat st{};
    if (r > 0
        && h::trigger_ino != 0
        && ::fstat(fd, &st) == 0
        && st.st_ino == h::trigger_ino
        && st.st_dev == h::trigger_dev) {
        h::count += h::step;
        h::publish();
    }
    return r;
}
