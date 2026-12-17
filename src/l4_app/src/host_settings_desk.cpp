// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/host_settings_desk.h"

namespace mister::app {

HostSettingsDesk::HostSettingsDesk(
    HostSettingsPaths paths,
    infra::OptRef<ServicesViewCell> view
) noexcept
    : writer_(paths),
      view_(view) {}

std::optional<Event::HostEdited> HostSettingsDesk::on(
    const UiRequest::SetServiceSwitch& req,
    const UiRequest::Head&
) noexcept {
    TASTY_SEAT_BODY(HostSettingsDesk);
    return Event::HostEdited{
        .edit = HostEdit::Switch,
        .which = req.which,
        .verdict = writer_.set(req.which, req.value)
    };
}

std::optional<Event::HostEdited> HostSettingsDesk::on(
    const UiRequest::SetTimeZone& req,
    const UiRequest::Head&
) noexcept {
    TASTY_SEAT_BODY(HostSettingsDesk);
    return Event::HostEdited{.edit = HostEdit::TimeZone, .verdict = writer_.set_zone(req.zone)};
}

std::optional<Event::HostEdited> HostSettingsDesk::on(
    const UiRequest::SetStorageDevice& req,
    const UiRequest::Head&
) noexcept {
    TASTY_SEAT_BODY(HostSettingsDesk);
    return Event::HostEdited{
        .edit = HostEdit::StorageDevice,
        .verdict = writer_.set_storage(req.device)
    };
}

std::optional<Event::HostEdited> HostSettingsDesk::on(
    const UiRequest::ReadServices&,
    const UiRequest::Head&
) noexcept {
    TASTY_SEAT_BODY(HostSettingsDesk);
    return std::nullopt;
}

void HostSettingsDesk::publish() noexcept {
    TASTY_SEAT_BODY(HostSettingsDesk);
    if (view_)
        view_->publish(writer_.read());
}

}
