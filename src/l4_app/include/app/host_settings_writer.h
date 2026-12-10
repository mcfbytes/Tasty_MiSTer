// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/host_settings_paths.h"
#include "app/services_view.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/host_values.h"

namespace mister::app {

class HostSettingsWriter {
    TASTY_SEAT_RESIDENT(Main);

public:
    explicit HostSettingsWriter(HostSettingsPaths paths = HostSettingsPaths{}) noexcept
        : paths_(paths) {}

    [[nodiscard]] ServicesView read() const noexcept;
    [[nodiscard]] HostEditVerdict set(ServiceSwitch which, SwitchValue value) noexcept;

    [[nodiscard]] HostEditVerdict set_zone(os::TzName zone) noexcept;

    [[nodiscard]] HostEditVerdict set_storage(StorageDevice device) noexcept;

    [[nodiscard]] StorageDevice next_storage() const noexcept;

private:
    HostSettingsPaths paths_;
};

}
