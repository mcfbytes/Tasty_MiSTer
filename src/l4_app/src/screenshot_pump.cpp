// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/screenshot_pump.h"

#include "app/event.h"
#include "infra/error.h"

namespace mister::app {

void ScreenshotPump::follow_format_() noexcept {
    if (!config_ || !config_reader_.take_if_changed(*config_, config_body_))
        return;
    format_ = ScreenshotQueue::format_of(config_body_.screenshot_image_format());
}

bool ScreenshotPump::take(std::string_view path, bool scaled) noexcept {
    TASTY_SEAT_BODY(ScreenshotPump);
    follow_format_();
    auto shot = shots_.arm();

    if (!shot)
        return true;
    (void)shot->path.assign(path);
    shot->scaled = scaled;
    shot->format = format_;
    shot->ok = false;
    shots_.submit(std::move(shot));
    armed_.add();
    return true;
}

void ScreenshotPump::serve() noexcept {
    TASTY_SEAT_BODY(ScreenshotPump);
    while (auto res = shots_.reap()) {

        const bool wrote = res.completed() && res->ok;
        reaped_.add();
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
