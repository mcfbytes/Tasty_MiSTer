// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>

#include "app/info_sink.h"
#include "app/notice_list.h"
#include "infra/seat.h"

namespace mister::fw {

class MenuInfoSink final : public app::InfoSink {
    TASTY_SEAT_RESIDENT(Ui);

public:
    MenuInfoSink() noexcept = default;

    void info(app::InfoId id, std::chrono::milliseconds = {}) override {
        TASTY_SEAT_BODY(MenuInfoSink);
        notices_.add({.id = id});
    }

    void progress(app::InfoId id, cores::Progress p) override {
        TASTY_SEAT_BODY(MenuInfoSink);
        notices_.add({.id = id, .progress = p});
    }

    [[nodiscard]] app::NoticeList& list() noexcept { return notices_; }

private:
    app::NoticeList notices_{};
};

}
