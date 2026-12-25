// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <limits>
#include <span>
#include <string_view>

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/error.h"
#include "infra/unique_fd.h"
#include "infra/xthread/diag_log.h"

namespace mister::infra::xthread {

struct DiagLogBound {
    ByteCount head;
    ByteCount tail;
    ByteCount ceiling;

    static constexpr ByteCount kLineSlack{4 * (DiagLog::kMaxLine + 1)};

    [[nodiscard]] constexpr bool valid() const noexcept {
        return ceiling >= head + tail + tail + kLineSlack;
    }

    [[nodiscard]] constexpr ByteCount most_moved() const noexcept {
        return ceiling - head - kLineSlack;
    }
};

inline constexpr DiagLogBound kDiagLogBound{
    .head = ByteCount{1u << 20},
    .tail = ByteCount{3u << 20},
    .ceiling = ByteCount{8u << 20}
};
static_assert(kDiagLogBound.valid());

class DiagLogTrim {
public:
    [[nodiscard]] static Ex<ByteCount> run(const DiagLog& log, const DiagLogBound& bound) noexcept {
        return cut(reopen_(log), bound);
    }

    [[nodiscard]] static Ex<ByteCount> cut(const UniqueFd& fd, const DiagLogBound& bound) noexcept {
        if (!fd.valid())
            return refused_();
        struct stat st = {};
        if (::fstat(fd.get(), &st) != 0)
            return refused_();
        const ByteCount size = count_(st.st_size);
        if (size <= bound.ceiling)
            return ByteCount{};

        const ByteOffset head_end = line_start_(fd, ByteOffset::of(bound.head));
        const ByteOffset tail_start = line_start_(fd, ByteOffset::of(size - bound.tail));
        const ByteCount removed = tail_start - head_end;

        timespec now{};
        (void)::clock_gettime(CLOCK_MONOTONIC, &now);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::seconds{now.tv_sec} + std::chrono::nanoseconds{now.tv_nsec}
        );
        char text[DiagLog::kTruncRecordMax];
        (void)std::snprintf(
            text,
            sizeof text,
            "{\"t\":\"cut\",\"ms\":%lld,\"bytes\":%zu}\n",
            static_cast<long long>(ms.count()),
            removed.size()
        );
        const std::string_view marker{text};
        if (!write_at_(fd, marker, head_end))
            return refused_();
        const ByteOffset moved_to = head_end + ByteCount{marker.size()};

        std::array<char, kChunk> chunk{};
        ByteCount moved{};
        for (;;) {
            const Ex<ByteCount> got = read_at_(fd, chunk, tail_start + moved);
            if (!got)
                return std::unexpected(got.error());
            if (got->empty())
                break;

            if (moved + *got > bound.most_moved()) {
                return std::unexpected(moved.refusal(Errc::short_write, ERR_SITE()));
            }
            const std::span<const char> part = got->first_in(std::span<char>{chunk});
            if (!write_at_(fd, part, moved_to + moved))
                return refused_();
            moved += *got;
        }
        if (::ftruncate(fd.get(), seek_(moved_to + moved)) != 0)
            return refused_();
        return removed;
    }

private:
    static constexpr std::size_t kChunk = DiagLog::kMaxLine + 1;

    [[nodiscard]] static UniqueFd reopen_(const DiagLog& log) noexcept {
        if (!log.is_open())
            return {};
        static constexpr char kOwn[] = "/proc/self/fd/%d";

        char self[sizeof kOwn + std::numeric_limits<int>::digits10];
        std::snprintf(self, sizeof self, kOwn, log.fd_.get());
        return UniqueFd{::open(self, O_RDWR | O_CLOEXEC)};
    }

    [[nodiscard]] static std::unexpected<Error> refused_() noexcept {
        return std::unexpected(errno_error(Errc::os, ERR_SITE(), errno));
    }

    [[nodiscard]] static ::off_t seek_(ByteOffset at) noexcept {
        return static_cast<::off_t>(at.bytes());
    }

    [[nodiscard]] static ByteCount count_(::off_t n) noexcept {
        return ByteCount::of(static_cast<std::uint64_t>(n));
    }

    [[nodiscard]] static Ex<ByteCount> read_at_(
        const UniqueFd& fd,
        std::span<char> into,
        ByteOffset at
    ) noexcept {
        for (;;) {
            const ::ssize_t got = ::pread(fd.get(), into.data(), into.size(), seek_(at));
            if (got >= 0)
                return count_(got);
            if (errno != EINTR)
                return refused_();
        }
    }

    [[nodiscard]] static ByteOffset line_start_(const UniqueFd& fd, ByteOffset at) noexcept {
        std::array<char, kChunk> chunk{};
        const Ex<ByteCount> got = read_at_(fd, chunk, at - ByteCount{1});
        if (!got)
            return at;
        const std::span<const char> part = got->first_in(std::span<char>{chunk});
        const std::size_t newline = std::string_view{part.data(), part.size()}.find('\n');
        return newline == std::string_view::npos ? at : at + ByteCount{newline};
    }

    [[nodiscard]] static bool write_at_(
        const UniqueFd& fd,
        std::span<const char> from,
        ByteOffset at
    ) noexcept {
        while (!from.empty()) {
            const ::ssize_t put = ::pwrite(fd.get(), from.data(), from.size(), seek_(at));
            if (put < 0 && errno == EINTR)
                continue;
            if (put <= 0)
                return false;
            const ByteCount done = count_(put);
            from = done.past_in(from);
            at += done;
        }
        return true;
    }
};

}
