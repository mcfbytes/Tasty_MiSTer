// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/hd/page_description.h"

namespace mister::ui {

struct Footnote {
    decltype(app::hd::PageDescription::help) help{};
    decltype(app::hd::PageDescription::key_line) key_line{};
    decltype(app::hd::PageDescription::banner) banner{};
};

}
