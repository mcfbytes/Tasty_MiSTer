// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/dir_watch.h"

#include <sys/inotify.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <utility>

#include "os/write_all.h"

namespace mister::os {

namespace {

constexpr std::array<std::pair<DirEvent, std::uint32_t>, infra::ordinal(DirEvent::kCount)>
    kInotifyBits{
        {{DirEvent::Modified, IN_MODIFY},
         {DirEvent::Created, IN_CREATE},
         {DirEvent::Deleted, IN_DELETE},
         {DirEvent::Written, IN_CLOSE_WRITE},
         {DirEvent::MovedIn, IN_MOVED_TO},
         {DirEvent::Overflowed, IN_Q_OVERFLOW}}
};

std::uint32_t inotify_mask(DirEvents events) noexcept {
    std::uint32_t mask = 0;
    for (const auto& [event, bit] : kInotifyBits)
        if (events.contains(event))
            mask |= bit;
    return mask;
}

}

Ex<DirWatch> DirWatch::open(std::string_view dir, DirEvents watched) {
    UniqueFd inotify{::inotify_init1(IN_NONBLOCK | IN_CLOEXEC)};
    if (!inotify.valid())
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    const std::string path(dir);

    watched.remove(DirEvent::Overflowed);
    if (::inotify_add_watch(inotify.get(), path.c_str(), inotify_mask(watched)) < 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return DirWatch{std::move(inotify)};
}

Ex<bool> DirWatch::drain(DirEvents edges) noexcept {
    return drain_(edges, std::nullopt);
}

Ex<bool> DirWatch::drain(DirEvents edges, std::string_view name) noexcept {
    return drain_(edges, name);
}

Ex<bool> DirWatch::drain_(DirEvents edges, std::optional<std::string_view> name) noexcept {
    const std::uint32_t mask = inotify_mask(edges);
    alignas(struct inotify_event) char buf[4096];
    bool hit = false;
    while (true) {
        const auto got = read_some(inotify_, std::as_writable_bytes(std::span{buf}));
        if (!got)
            return std::unexpected(got.error());
        if (!*got || (*got)->empty())
            break;
        const std::size_t n = (*got)->size();
        std::size_t off = 0;
        while (off + sizeof(struct inotify_event) <= n) {
            struct inotify_event ev{};
            std::memcpy(&ev, buf + off, sizeof ev);
            const char* const entry = buf + off + sizeof ev;
            off += sizeof(struct inotify_event) + ev.len;
            if ((ev.mask & mask) == 0)
                continue;
            if ((ev.mask & IN_Q_OVERFLOW) != 0) {
                hit = true;
                continue;
            }
            if (ev.len == 0)
                continue;

            if (!name || std::string_view{entry, ::strnlen(entry, ev.len)} == *name)
                hit = true;
        }
    }
    return hit;
}

}
