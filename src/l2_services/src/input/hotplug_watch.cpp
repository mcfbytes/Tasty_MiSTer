// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/hotplug_watch.h"

#include <utility>

#include "infra/prelude.h"

namespace mister::svc::input {

Ex<HotplugWatch> HotplugWatch::open(std::string_view dir) {
    auto watch = os::DirWatch::open(
        dir,
        os::DirEvents::of({os::DirEvent::Modified, os::DirEvent::Created, os::DirEvent::Deleted})
    );
    if (!watch)
        return std::unexpected(watch.error());
    return HotplugWatch{std::move(*watch)};
}

Ex<void> HotplugWatch::on_ready() {

    const Ex<bool> changed = watch_.drain(
        os::DirEvents::of({os::DirEvent::Created, os::DirEvent::Deleted})
    );
    if (!changed)
        return std::unexpected(changed.error());

    if (*changed)
        pending_ = true;
    return {};
}

}
