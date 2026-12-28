// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "infra/indexed_array.h"
#include "svc/input/analog_xy.h"
#include "svc/input/dial_report.h"
#include "svc/input/engine_types.h"
#include "svc/input/key_event.h"
#include "svc/input/stick_index.h"
#include "svc/types.h"

namespace mister::svc::input {

struct DeviceReport {
    JoyMask buttons{};
    bool buttons_changed = false;
    JoyMask menu_buttons{};
    infra::IndexedArray<AnalogXy, kSticks.size(), StickIndex> stick{};
    infra::IndexedArray<bool, kSticks.size(), StickIndex> stick_changed{};
    MouseMotion motion{};
    proto::MouseButtons mouse_buttons{};
    bool mouse_changed = false;

    KeyEventBatch keys{};
    std::size_t own_keys = 0;
    std::uint16_t axis_edges = 0;
    std::uint16_t mouse_remainder = 0;
    std::uint16_t quirk_drops = 0;

    std::uint8_t osd_makes = 0;
    std::uint8_t osd_breaks = 0;
    bool gun_aimed = false;
    HeldFires fires{};
    DialReport dials{};
};

}
