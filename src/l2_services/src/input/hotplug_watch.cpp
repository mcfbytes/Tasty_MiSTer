// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/hotplug_watch.h"

#include <sys/inotify.h>
#include <unistd.h>

#include <cstddef>
#include <cstring>
#include <span>
#include <string>

#include "infra/prelude.h"
#include "input_service_detail.h"
#include "os/write_all.h"

namespace mister::svc::input {

Ex<HotplugWatch> HotplugWatch::open(std::string_view dir) {
    UniqueFd inotify{::inotify_init1(IN_NONBLOCK | IN_CLOEXEC)};
    if (!inotify.valid())
        return std::unexpected(os_error(ERR_SITE()));
    const std::string path(dir);
    if (::inotify_add_watch(inotify.get(), path.c_str(), IN_MODIFY | IN_CREATE | IN_DELETE) < 0) {
        return std::unexpected(os_error(ERR_SITE()));
    }
    return HotplugWatch{std::move(inotify)};
}

Ex<void> HotplugWatch::on_ready() {

    alignas(struct inotify_event) char buf[4096];
    bool changed = false;
    while (true) {
        const auto got = os::read_some(inotify_, std::as_writable_bytes(std::span{buf}));
        if (!got)
            return std::unexpected(got.error());
        if (!*got || (*got)->empty())
            break;
        const std::size_t n = (*got)->size();
        std::size_t off = 0;
        while (off + sizeof(struct inotify_event) <= n) {
            struct inotify_event ev{};
            std::memcpy(&ev, buf + off, sizeof ev);
            if (ev.len != 0 && (ev.mask & (IN_CREATE | IN_DELETE)) != 0)
                changed = true;
            off += sizeof(struct inotify_event) + ev.len;
        }
    }

    if (changed)
        pending_ = true;
    return {};
}

}
