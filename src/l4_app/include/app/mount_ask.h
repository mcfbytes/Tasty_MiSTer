// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/path_text.h"
#include "app/slot_holding.h"
#include "app/types.h"
#include "app/ui_request.h"
#include "cores/disc_restart.h"
#include "proto/types.h"

namespace mister::app {

struct MountAsk {
    UiRequest::Kind which = UiRequest::Kind::MountImage;
    proto::IoIndex index{};
    PathText path{};
    CorrelationTag tag{};
    std::optional<proto::FioIndexByte> index_word{};

    enum class Servant : std::uint8_t { None, Image, Control, Save };
    Servant servant = Servant::None;

    SlotSource source = SlotSource::User;

    std::optional<proto::FioIndexByte> shown_word{};
    cores::DiscRestart restart = cores::DiscRestart::ByFolder;
};

}
