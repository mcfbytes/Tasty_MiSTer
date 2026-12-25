// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/log_rec.h"
#include "hal/load_refusal.h"
#include "hal/load_refusal_sink.h"
#include "infra/seat.h"
#include "infra/xthread/diag_log.h"

namespace mister::fw {

void append_load_refused(
    xthread::DiagLog& diag,
    const app::LogRec::LoadRefused& a,
    const app::LogRec::Head& h
) noexcept;

class LoadRefusalLog final : public hal::ILoadRefusalSink {
    TASTY_SEAT_RESIDENT(Main);

public:
    explicit constexpr LoadRefusalLog(const char* diag_path) noexcept : path_(diag_path) {}

    void refused(hal::LoadRefusal why) noexcept override;

private:
    const char* path_;
};

}
