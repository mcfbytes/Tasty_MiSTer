// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/event.h"
#include "app/host_settings_paths.h"
#include "app/host_settings_writer.h"
#include "app/services_view.h"
#include "app/ui_request.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"

namespace mister::app {

class HostSettingsDesk {
    TASTY_SEAT_RESIDENT(Main);

public:
    HostSettingsDesk(HostSettingsPaths paths, infra::OptRef<ServicesViewCell> view) noexcept;
    HostSettingsDesk(const HostSettingsDesk&) = delete;
    HostSettingsDesk& operator=(const HostSettingsDesk&) = delete;

    [[nodiscard]] std::optional<Event::HostEdited> on(
        const UiRequest::SetServiceSwitch& req,
        const UiRequest::Head& head
    ) noexcept;
    [[nodiscard]] std::optional<Event::HostEdited> on(
        const UiRequest::SetTimeZone& req,
        const UiRequest::Head& head
    ) noexcept;
    [[nodiscard]] std::optional<Event::HostEdited> on(
        const UiRequest::SetStorageDevice& req,
        const UiRequest::Head& head
    ) noexcept;
    [[nodiscard]] std::optional<Event::HostEdited> on(
        const UiRequest::ReadServices& req,
        const UiRequest::Head& head
    ) noexcept;

    void publish() noexcept;

private:
    HostSettingsWriter writer_;
    infra::OptRef<ServicesViewCell> view_{};
};

}
