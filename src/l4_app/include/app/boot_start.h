// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/boot_args.h"
#include "app/ui_request.h"

namespace mister::app {

struct BootStart {

    std::optional<UiRequest::LoadCore> load;

    std::string_view companion;

    bool offers_bootcore = true;

    [[nodiscard]] static BootStart of(
        const std::optional<UiRequest::LoadCore>& load,
        const BootArgs& argv,
        bool awaits_usb
    ) noexcept {
        return BootStart{
            .load = load,
            .companion = argv.companion.value_or(""),
            .offers_bootcore = !argv.names_core() && !awaits_usb
        };
    }
};

}
