// SPDX-License-Identifier: GPL-3.0-or-later
#include "zone_watch.h"

#include <utility>

#include "infra/path_parts.h"

namespace mister::fw {

namespace {

constexpr os::DirEvents kZoneEvents = os::DirEvents::of(
    {os::DirEvent::Written, os::DirEvent::MovedIn, os::DirEvent::Created}
);

constexpr os::DirEvents kZoneEdges = kZoneEvents.united(
    os::DirEvents::of({os::DirEvent::Overflowed})
);

std::optional<os::DirWatch> watch_dir_of(std::string_view zone_file) noexcept {
    const std::optional<std::string_view> dir = infra::dirname(zone_file);
    if (!dir || dir->empty())
        return std::nullopt;
    auto watch = os::DirWatch::open(*dir, kZoneEvents);
    if (!watch)
        return std::nullopt;
    return std::optional<os::DirWatch>{std::move(*watch)};
}

}

ZoneWatch::ZoneWatch(std::string_view zone_file, ZoneKick& kick) noexcept
    : name_(infra::basename(zone_file)),
      kick_(kick),
      watch_(watch_dir_of(zone_file)) {}

bool ZoneWatch::serve() noexcept {
    TASTY_SEAT_BODY(ZoneWatch);
    if (!watching())
        return false;
    const Ex<bool> changed = watch_->drain(kZoneEdges, name_);
    if (!changed) {
        lost_ = true;
        (void)kick_.kick_once();
        return false;
    }
    if (*changed)
        (void)kick_.kick_once();
    return true;
}

}
