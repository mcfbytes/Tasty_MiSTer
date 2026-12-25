// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/api/api_notice.h"
#include "app/api/api_reason.h"
#include "infra/error.h"
#include "infra/json_line_out.h"
#include "infra/seat.h"

namespace mister::app::api {

class NoticeWriter {
    TASTY_SEAT_EXEMPT(component);

public:
    explicit NoticeWriter(infra::JsonLineOut& out) noexcept : out_(out) {}

    void on(const ApiNotice::Info& a) noexcept {
        out_.str("kind", "info");
        out_.str("text_key", text_key_of(a.id).value_or(std::string_view{}));
        out_.null("slot");
        out_.null("reason");
    }

    void on(const ApiNotice::Advisory& a) noexcept {
        out_.str("kind", "advisory");
        out_.null("text_key");
        out_.null("slot");
        out_.str("reason", infra::errc_name(a.why).value_or("unknown"));
    }

    void on(const ApiNotice::Refused& a) noexcept {
        out_.str("kind", "refused");
        out_.null("text_key");
        out_.null("slot");
        out_.str("reason", name(a.reason));
    }

    void on(const ApiNotice::MountRefused& a) noexcept {
        out_.str("kind", "mount_refused");
        out_.null("text_key");
        out_.digits("slot", a.slot.io_index().text());
        out_.str("reason", name(a.reason));
    }

    void misrouted(const ApiNotice&) noexcept { nothing(); }

    void nothing() noexcept {
        out_.null("kind");
        out_.null("text_key");
        out_.null("slot");
        out_.null("reason");
    }

private:
    infra::JsonLineOut& out_;
};

}
