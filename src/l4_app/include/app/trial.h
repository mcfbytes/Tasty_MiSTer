// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::app {

enum class TrialEndAct : std::uint8_t { Keep, Revert };

enum class TrialAnswer : std::uint8_t {
    Applied,
    NoEffect,
    Busy,
    Refused,
    Reverted,
    BackstopReverted,
    Kept,
    KeepFailed,
    NeedsGame,
    kCount,
};

enum class RescueAct : std::uint8_t {
    SafePicture,
    NextAnalogSet,
    Keep,
    RestoreBackup,
    GoBack,
    kCount,
};

enum class RescueVerdict : std::uint8_t {
    Applied,
    Reloading,
    Written,
    NoBackup,
    WriteFailed,
    Refused,
    kCount,
};

}
