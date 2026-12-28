// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/screenshot_pump.h"

#include "app/event.h"
#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "infra/error.h"

namespace mister::app {

void ScreenshotPump::follow_format_() noexcept {
    if (!config_ || !config_reader_.take_if_changed(*config_, config_body_))
        return;
    format_ = ScreenshotQueue::format_of(config_body_.screenshot_image_format());
}

cores::FolderName ScreenshotPump::folder_() const noexcept {
    if (!identity_)
        return {};
    const auto id = identity_->copy();
    return id ? folders_of(*id).save : cores::FolderName{};
}

bool ScreenshotPump::take(std::string_view path, bool scaled) noexcept {
    TASTY_SEAT_BODY(ScreenshotPump);

    (void)submit_(path, scaled, ShotTicket{});
    return true;
}

std::optional<ShotTicket> ScreenshotPump::take_ticketed(
    const ShotName& name,
    bool scaled
) noexcept {
    TASTY_SEAT_BODY(ScreenshotPump);
    const ShotTicket ticket = newest_.next();
    if (!submit_(name.view(), scaled, ticket))
        return std::nullopt;
    newest_ = ticket;
    return ticket;
}

ShotOutcome ScreenshotPump::outcome(ShotTicket ticket) const noexcept {
    const auto ended = ended_.oldest_where([ticket](const Ended& e) { return e.ticket == ticket; });
    return ended ? ended->outcome : ShotOutcome{};
}

bool ScreenshotPump::submit_(std::string_view path, bool scaled, ShotTicket ticket) noexcept {
    follow_format_();
    auto shot = shots_.arm();
    if (!shot)
        return false;
    (void)shot->path.assign(path);
    shot->folder = folder_();
    shot->scaled = scaled;
    shot->format = format_;
    shot->ok = false;
    shot->ticket = ticket;
    shot->verdict = ShotVerdict::Pending;
    shot->written.clear();
    shots_.submit(std::move(shot));
    armed_.add();
    return true;
}

void ScreenshotPump::serve() noexcept {
    TASTY_SEAT_BODY(ScreenshotPump);
    while (auto res = shots_.reap()) {

        const bool wrote = res.completed() && res->ok;
        reaped_.add();
        if (res->ticket != ShotTicket{}) {

            const ShotVerdict verdict = res.completed() ? res->verdict : ShotVerdict::Failed;
            ended_.push_newest(Ended{res->ticket, {.verdict = verdict, .name = res->written}});
        }
        if (!sink_)
            continue;
        sink_->deliver(
            infra::make<Event>(
                Event::InfoRequest{
                    .id = wrote ? InfoId::ScreenshotWritten : InfoId::ScreenshotFailed
                },
                Event::Head{ERR_SITE(), {}, res->tag}
            )
        );
    }
}

void ScreenshotPump::on_stop() noexcept {
    TASTY_SEAT_BODY(ScreenshotPump);
    serve();
}

}
