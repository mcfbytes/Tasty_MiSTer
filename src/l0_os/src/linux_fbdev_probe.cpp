// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/linux_fbdev_probe.h"

#include "infra/prelude.h"
#include "os/file_create.h"

namespace mister::os {

Ex<IFbdevProbe::Facts> LinuxFbdevProbe::read(const char* node) const {
    if (node == nullptr)
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    auto fd = open_existing(node, OpenFlags::read_only());
    if (!fd)
        return std::unexpected(fd.error().refusal(Errc::os, ERR_SITE()));
    const Framebuffer fb = Framebuffer::adopt(std::move(*fd));
    const auto window = fb.window();
    const auto mode = fb.mode();
    if (!window || !mode)
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    return Facts{.window = *window, .mode = *mode};
}

}
