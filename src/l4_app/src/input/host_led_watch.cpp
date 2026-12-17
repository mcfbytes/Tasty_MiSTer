// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/host_led_watch.h"

#include <cstddef>
#include <span>
#include <string>
#include <utility>

#include "infra/prelude.h"
#include "os/file_create.h"
#include "os/positioned_io.h"
#include "os/types.h"

namespace mister::app::input {

HostLedWatch::HostLedWatch(UniqueFd fd, xthread::WakeFlag& activity) noexcept
    : fd_(static_cast<UniqueFd&&>(fd)),
      activity_(&activity) {}

Ex<HostLedWatch> HostLedWatch::open(std::string_view node, xthread::WakeFlag& activity) noexcept {
    return open_at(kSysfsLeds, node, activity);
}

Ex<HostLedWatch> HostLedWatch::open_at(
    std::string_view prefix,
    std::string_view node,
    xthread::WakeFlag& activity
) noexcept {
    if (node.empty())
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    std::string path{prefix};
    path.append(node);
    path.append(kAttribute);
    auto fd = os::open_existing(path.c_str(), os::OpenFlags::read_only());
    if (!fd)
        return std::unexpected(fd.error().refusal(Errc::os, ERR_SITE()));
    return HostLedWatch{std::move(*fd), activity};
}

void HostLedWatch::on_ready() noexcept {
    char buf[16];
    const auto n = os::pread_at(
        fd_,
        std::as_writable_bytes(std::span(buf, sizeof buf - 1)),
        os::SeekOffset{}
    );
    if (n && n->size() > 0 && buf[0] != '0')
        activity_->request();
}

}
