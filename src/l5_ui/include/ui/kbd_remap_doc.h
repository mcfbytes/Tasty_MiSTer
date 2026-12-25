// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "app/input/capture_hit.h"
#include "app/input/device_roster.h"
#include "infra/seat.h"
#include "svc/input/key_layer.h"
#include "svc/types.h"
#include "ui/map_sources.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::ui {

class KbdRemapDoc final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] static KbdRemapDoc load(
        const app::input::RosterEntry& device,
        const MapSources& from
    );

    [[nodiscard]] static KbdRemapDoc load(
        const app::input::CaptureHit& from_key,
        const MapSources& from
    );

    [[nodiscard]] static bool forget(
        const app::input::RosterEntry& device,
        app::recents::UiWriteLane& writes
    );

    [[nodiscard]] static bool forget(
        const app::input::CaptureHit& from_key,
        app::recents::UiWriteLane& writes
    );

    KbdRemapDoc(KbdRemapDoc&&) noexcept;
    KbdRemapDoc& operator=(KbdRemapDoc&&) noexcept;
    ~KbdRemapDoc();

    [[nodiscard]] std::optional<svc::EvdevCode> target(svc::EvdevCode from) const noexcept;

    [[nodiscard]] bool set(svc::input::KeyRemap::Refresh entry) noexcept;
    void clear(svc::EvdevCode from) noexcept;
    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] bool save(app::recents::UiWriteLane& writes) const;

private:
    struct Impl;
    explicit KbdRemapDoc(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

}
