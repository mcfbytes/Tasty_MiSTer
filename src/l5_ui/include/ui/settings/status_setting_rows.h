// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/audio_filter_rows.h"
#include "ui/row.h"
#include "ui/settings/setting_layout.h"
#include "ui/types.h"

namespace mister::ui {

struct PageContext;

[[nodiscard]] std::unique_ptr<IRow> status_setting_row(
    StatusSetting setting,
    const PageContext& ctx
);

}
