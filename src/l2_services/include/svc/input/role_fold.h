// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/indexed_array.h"
#include "svc/input/engine_types.h"
#include "svc/types.h"

namespace mister::svc::input {

class InputDevice;

using PlayerMasks = infra::IndexedArray<JoyMask, kMaxPlayers, PlayerIndex>;

[[nodiscard]] bool fold_roles(const InputDevice& d, KbdEmu mode, PlayerMasks& masks) noexcept;

[[nodiscard]] bool role_reads_keys(const InputDevice& d, KbdEmu mode) noexcept;

[[nodiscard]] bool role_takes_key(const InputDevice& d, EvdevCode code) noexcept;

}
