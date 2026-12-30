// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/usb_wait_page.h"

#include <chrono>
#include <memory>
#include <string_view>
#include <utility>

#include "app/hd/page_description.h"
#include "app/ui_request.h"
#include "infra/decimal_text.h"
#include "infra/fixed_str.h"
#include "infra/percent.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/status_port.h"
#include "ui/ui_event.h"

namespace mister::ui {
namespace {

constexpr std::string_view kTitle = "Message";
constexpr RowCount kWaitOsdRows{8};

constexpr OsdRow kWaitingRow{2};
constexpr OsdRow kSecondsRow{4};
constexpr OsdRow kCancelRow{7};
constexpr OsdRow kLastWordRow{3};
constexpr OsdRow kFallBackRow{4};
constexpr std::string_view kWaitingLine = "     Waiting for USB...";
constexpr std::string_view kSecondsIndent = "             ";
constexpr std::string_view kCancelLine = "  OSD/USER or ESC to cancel";
constexpr std::string_view kCanceledLine = "         Canceled!";
constexpr std::string_view kNotFoundLine = "     No USB storage found";
constexpr std::string_view kFallBackLine = "   Falling back to SD card";

constexpr std::string_view kHdTitle = "Waiting for the USB drive";
constexpr std::string_view kHdSecondsCancel = " s left - press any button to use the SD card";
constexpr std::string_view kHdCanceled = "Canceled: using the SD card";
constexpr std::string_view kHdNotFound = "No USB drive found: using the SD card";

constexpr std::chrono::seconds kLastNumber{1};

using Line = FixedStr<32, StrFit::Clip>;

}

PageId UsbWaitPage::id() const {
    TASTY_SEAT_BODY(UsbWaitPage);
    return PageId::UsbWait;
}

PageFacts UsbWaitPage::facts() const {
    TASTY_SEAT_BODY(UsbWaitPage);
    PageFacts f{};
    f.osd_rows = kWaitOsdRows;
    f.allows_global_hotkeys = false;
    f.captures_keys = true;
    f.wake_every_round = true;
    f.takes_osd_button_backspace = true;
    f.outlives_root = true;
    return f;
}

MenuMask UsbWaitPage::mask(const PageView&) const {
    TASTY_SEAT_BODY(UsbWaitPage);
    return MenuMask{};
}

bool UsbWaitPage::walk(PageWalk&, const PageView&) const {
    TASTY_SEAT_BODY(UsbWaitPage);
    return false;
}

app::StatusDemand UsbWaitPage::status_demand() const {
    TASTY_SEAT_BODY(UsbWaitPage);
    return app::StatusDemand::vitals();
}

infra::Tally UsbWaitPage::refusals() const noexcept {
    TASTY_SEAT_BODY(UsbWaitPage);
    return refusals_;
}

void UsbWaitPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(UsbWaitPage);
    if (at.ctx.clock)
        say_(Shows::Count, kCountFrom + kLastNumber, *at.ctx.clock);
}

void UsbWaitPage::say_(
    Shows what,
    std::chrono::milliseconds stands,
    const os::IClock& clock
) noexcept {
    shows_ = what;
    due_ = os::Deadline::in(clock, stands);
}

void UsbWaitPage::owe_(app::StorageDevice drive, const os::IClock& clock) noexcept {
    ask_ = Ask{.drive = drive, .gives_up = os::Deadline::in(clock, kAskFor)};
}

Transition UsbWaitPage::press_ask_(Ask& ask, PageContext& ctx, const os::IClock& clock) {
    if (ask.gives_up.expired(clock))
        return Transition::pop();
    if (!ask.next.expired(clock))
        return Transition{};
    ask.next = os::Deadline::in(clock, kAskEvery);
    if (!push_ask(ctx.ui_requests, app::UiRequest::SetStorageDevice{.device = ask.drive}))
        refusals_.add();
    return Transition{};
}

Transition UsbWaitPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(UsbWaitPage);
    if (!at.ctx.clock)
        return Transition::pop();
    const os::IClock& clock = *at.ctx.clock;
    const bool pressed = std::exchange(cancel_, false);

    if (at.ctx.status_port && at.ctx.status_port->restart_owed())
        return Transition{};

    const bool usb_owed = ask_ && ask_->drive == app::StorageDevice::Usb;
    if (usb_owed && !at.ctx.sys.usb_mounted)
        ask_.reset();
    if (ask_)
        return press_ask_(*ask_, at.ctx, clock);
    if (shows_ != Shows::Count) {
        if (due_.expired(clock))
            owe_(app::StorageDevice::SdCard, clock);
    } else if (pressed) {
        say_(Shows::Canceled, kCanceledShows, clock);
    } else if (at.ctx.sys.usb_mounted) {
        owe_(app::StorageDevice::Usb, clock);
    } else if (due_.expired(clock)) {
        say_(Shows::NotFound, kNotFoundShows, clock);
    } else {

        left_ = std::chrono::ceil<std::chrono::seconds>(due_.remaining(clock.now())) - kLastNumber;
    }
    return ask_ ? press_ask_(*ask_, at.ctx, clock) : Transition{};
}

Transition UsbWaitPage::handle(const UiEvent& ev, PageCall&) {
    TASTY_SEAT_BODY(UsbWaitPage);
    if (!ev.raw.is_release() || ev.buttons != UiButtonMask{})
        cancel_ = true;
    return Transition{};
}

bool UsbWaitPage::take_user_hold(UserHold hold, PageCall&) {
    TASTY_SEAT_BODY(UsbWaitPage);
    if (hold != UserHold::Began)
        return false;
    cancel_ = true;
    return true;
}

void UsbWaitPage::render(OsdRenderer& out, const PageView&) const {
    TASTY_SEAT_BODY(UsbWaitPage);
    out.set_title(kTitle);
    Line seconds{};
    (void)seconds.assign(kSecondsIndent);
    (void)seconds.append(infra::DecimalText{left_.count()}.view());
    for (RowCount r{}; r < kWaitOsdRows; r += kOneRow) {
        const OsdRow row = osd_row_at(r);
        std::string_view text{};
        switch (shows_) {
            case Shows::Count:
                if (row == kWaitingRow)
                    text = kWaitingLine;
                if (row == kSecondsRow)
                    text = seconds.view();
                if (row == kCancelRow)
                    text = kCancelLine;
                break;
            case Shows::Canceled:
                if (row == kLastWordRow)
                    text = kCanceledLine;
                break;
            case Shows::NotFound:
                if (row == kLastWordRow)
                    text = kNotFoundLine;
                if (row == kFallBackRow)
                    text = kFallBackLine;
                break;
        }
        out.text(row, text);
    }
}

bool UsbWaitPage::describe(app::hd::PageDescription& out, const PageView&) const {
    TASTY_SEAT_BODY(UsbWaitPage);
    out = {};
    (void)out.title.assign(kHdTitle);
    app::hd::PageDescription::Row& line = out.rows[0];
    line.kind = app::hd::PageDescription::RowKind::Text;
    out.row_count = kOneRow;
    switch (shows_) {
        case Shows::Canceled:
            (void)line.label.assign(kHdCanceled);
            break;
        case Shows::NotFound:
            (void)line.label.assign(kHdNotFound);
            break;
        case Shows::Count: {
            (void)line.label.assign(infra::DecimalText{left_.count()}.view());
            (void)line.label.append(kHdSecondsCancel);
            app::hd::PageDescription::Row& bar = out.rows[1];
            bar.kind = app::hd::PageDescription::RowKind::Bar;
            bar.fill = infra::Percent::share(
                infra::Percent::Spans{.part = left_, .whole = kCountFrom}
            );
            out.row_count += kOneRow;
            break;
        }
    }
    out.total = out.row_count;
    return true;
}

std::unique_ptr<Page> make_usb_wait_page() {
    return std::make_unique<UsbWaitPage>();
}

}
