// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/seat.h"

namespace mister::ui {

struct BrowserLaunch;
struct ConfirmLaunch;
struct DocumentLaunch;
struct ReaderLaunch;
struct ScriptLaunch;
struct TextEntryLaunch;

struct PageLaunches {
    TASTY_SEAT_RESIDENT(Ui);

    infra::OptRef<BrowserLaunch> browser{};
    infra::OptRef<ScriptLaunch> script{};
    infra::OptRef<ConfirmLaunch> confirm{};
    infra::OptRef<TextEntryLaunch> entry{};
    infra::OptRef<ReaderLaunch> reader{};
    infra::OptRef<DocumentLaunch> document{};
};

}
