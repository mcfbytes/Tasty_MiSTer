// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>

#include "svc/config/ini_document.h"
#include "svc/config/ini_edit.h"
#include "svc/config/safe_picture.h"
#include "svc/config_parser.h"

namespace mister::svc {

struct IniRescueEdit {
    SafeAnalogStep analog{};
    bool direct_video_off = false;
};

[[nodiscard]] std::expected<IniDocument, SettingVerdict> rescued(
    const IniDocument& doc,
    const IniRescueEdit& edit,
    const config_parser::PassNames& names
);

}
