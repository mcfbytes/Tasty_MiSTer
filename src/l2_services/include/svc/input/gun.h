// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/abs_value.h"
#include "svc/input/analog_xy.h"
#include "svc/input/axis_cal.h"
#include "svc/input/gun_cal.h"
#include "svc/input/gun_point.h"
#include "svc/input/engine_types.h"
#include "svc/input/quirk_id.h"
#include "svc/types.h"

namespace mister::svc::input {

class MapStore;
struct DeviceIdentity;
struct NodeFacts;

[[nodiscard]] std::optional<QuirkId> classify_gun(const NodeFacts& node) noexcept;

[[nodiscard]] std::optional<GunCal> load_gun_cal(
    const MapStore& maps,
    std::string_view core,
    const DeviceIdentity& id
);

struct CameraAxis {
    std::optional<AnalogXy::Axis> aims{};
    AbsValue value{};
};

class GunState {
    TASTY_SEAT_EXEMPT(component);

public:
    void bind(QuirkId quirk, std::optional<GunCal> cal) noexcept;

    [[nodiscard]] bool is_gun() const noexcept { return cal_.has_value(); }

    [[nodiscard]] AxisCal cal_for(EvdevCode code, const AxisCal& device_cal) const noexcept;

    [[nodiscard]] std::optional<CameraAxis> camera_axis(
        EvdevCode code,
        AbsValue value,
        const AxisCal& device_cal
    ) const noexcept;

    void note_raw(EvdevCode code, AbsValue value, const AxisCal& device_cal) noexcept;

    void note_key(EvdevCode code, bool pressed) noexcept;

    [[nodiscard]] GunPoint aim() const noexcept { return aim_; }

    void toggle_mode() noexcept;
    [[nodiscard]] std::optional<InputNotice> take_notice() noexcept;

private:
    std::optional<GunCal> cal_{};
    QuirkId family_ = QuirkId::None;
    GunPoint aim_{};
    bool aiming_ = false;
    bool touching_ = false;
    bool notice_owed_ = false;
};

[[nodiscard]] InputNotice gun_mode_notice(bool on) noexcept;

}
