// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "app/path_text.h"
#include "app/save_ref.h"
#include "app/types.h"
#include "hal/types.h"
#include "app/ui_request.h"
#include "cores/game_mark.h"
#include "cores/load_choice.h"
#include "infra/fixed_str.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::app {

enum class RefusalNotice : std::uint8_t { Silent, Browser };

struct ContentRequest {
    TASTY_SEAT_EXEMPT(component);
    PathText path{};
    proto::WideIoIndex slot{};
    hal::FabricAddr load_addr{};
    SaveRef save{};
    bool whole = false;
    ContentEdge edge = ContentEdge::Content;

    UiRequest::Kind asked{};
    CorrelationTag tag{};
    RefusalNotice notice = RefusalNotice::Silent;
    cores::LoadChoice choice{};
    cores::GameMark mark{};
};

static_assert(
    std::is_trivially_copyable_v<ContentRequest>,
    "the path rides the request, never a PathId"
);

}
