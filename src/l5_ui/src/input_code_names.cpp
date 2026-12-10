// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/input_code_names.h"

#include <linux/input-event-codes.h>

namespace mister::ui {

namespace {

using app::hd::PadPart;

struct CodeName {
    svc::EvdevCode code;
    std::string_view name;
    PadPart part = PadPart::None;
};

constexpr CodeName kCodes[] = {
    {svc::EvdevCode{KEY_ESC}, "Esc"},
    {svc::EvdevCode{KEY_1}, "1"},
    {svc::EvdevCode{KEY_2}, "2"},
    {svc::EvdevCode{KEY_3}, "3"},
    {svc::EvdevCode{KEY_4}, "4"},
    {svc::EvdevCode{KEY_5}, "5"},
    {svc::EvdevCode{KEY_6}, "6"},
    {svc::EvdevCode{KEY_TAB}, "Tab"},
    {svc::EvdevCode{KEY_ENTER}, "Enter"},
    {svc::EvdevCode{KEY_LEFTCTRL}, "Left Ctrl"},
    {svc::EvdevCode{KEY_LEFTSHIFT}, "Left Shift"},
    {svc::EvdevCode{KEY_Z}, "Z"},
    {svc::EvdevCode{KEY_X}, "X"},
    {svc::EvdevCode{KEY_C}, "C"},
    {svc::EvdevCode{KEY_RIGHTSHIFT}, "Right Shift"},
    {svc::EvdevCode{KEY_LEFTALT}, "Left Alt"},
    {svc::EvdevCode{KEY_SPACE}, "Space"},
    {svc::EvdevCode{KEY_RIGHTCTRL}, "Right Ctrl"},
    {svc::EvdevCode{KEY_RIGHTALT}, "Right Alt"},
    {svc::EvdevCode{KEY_HOME}, "Home"},
    {svc::EvdevCode{KEY_UP}, "Up", PadPart::DpadUp},
    {svc::EvdevCode{KEY_LEFT}, "Left", PadPart::DpadLeft},
    {svc::EvdevCode{KEY_RIGHT}, "Right", PadPart::DpadRight},
    {svc::EvdevCode{KEY_DOWN}, "Down", PadPart::DpadDown},
    {svc::EvdevCode{KEY_VOLUMEDOWN}, "Volume down"},
    {svc::EvdevCode{KEY_VOLUMEUP}, "Volume up"},
    {svc::EvdevCode{KEY_POWER}, "Power"},
    {svc::EvdevCode{KEY_MENU}, "Menu", PadPart::Menu},
    {svc::EvdevCode{KEY_BACK}, "Back", PadPart::Select},
    {svc::EvdevCode{KEY_PLAYPAUSE}, "Play/Pause"},
    {svc::EvdevCode{KEY_HOMEPAGE}, "Home button", PadPart::Menu},
    {svc::EvdevCode{KEY_RECORD}, "Record"},
    {svc::EvdevCode{KEY_SELECT}, "Select", PadPart::Select},
    {svc::EvdevCode{BTN_LEFT}, "Left click"},
    {svc::EvdevCode{BTN_RIGHT}, "Right click"},
    {svc::EvdevCode{BTN_MIDDLE}, "Middle click"},
    {svc::EvdevCode{BTN_SIDE}, "Side button"},
    {svc::EvdevCode{BTN_EXTRA}, "Extra button"},
    {svc::EvdevCode{BTN_TRIGGER}, "Trigger"},
    {svc::EvdevCode{BTN_THUMB}, "Thumb"},
    {svc::EvdevCode{BTN_THUMB2}, "Thumb 2"},
    {svc::EvdevCode{BTN_TOP}, "Top"},
    {svc::EvdevCode{BTN_TOP2}, "Top 2"},
    {svc::EvdevCode{BTN_PINKIE}, "Pinkie"},
    {svc::EvdevCode{BTN_BASE}, "Base 1"},
    {svc::EvdevCode{BTN_BASE2}, "Base 2"},
    {svc::EvdevCode{BTN_BASE3}, "Base 3"},
    {svc::EvdevCode{BTN_BASE4}, "Base 4"},
    {svc::EvdevCode{BTN_BASE5}, "Base 5"},
    {svc::EvdevCode{BTN_BASE6}, "Base 6"},
    {svc::EvdevCode{BTN_DEAD}, "Dead"},
    {svc::EvdevCode{BTN_SOUTH}, "South", PadPart::South},
    {svc::EvdevCode{BTN_EAST}, "East", PadPart::East},
    {svc::EvdevCode{BTN_C}, "C"},
    {svc::EvdevCode{BTN_NORTH}, "North", PadPart::North},
    {svc::EvdevCode{BTN_WEST}, "West", PadPart::West},
    {svc::EvdevCode{BTN_Z}, "Z"},
    {svc::EvdevCode{BTN_TL}, "L1", PadPart::L1},
    {svc::EvdevCode{BTN_TR}, "R1", PadPart::R1},
    {svc::EvdevCode{BTN_TL2}, "L2", PadPart::L2},
    {svc::EvdevCode{BTN_TR2}, "R2", PadPart::R2},
    {svc::EvdevCode{BTN_SELECT}, "Select", PadPart::Select},
    {svc::EvdevCode{BTN_START}, "Start", PadPart::Start},
    {svc::EvdevCode{BTN_MODE}, "Mode", PadPart::Menu},
    {svc::EvdevCode{BTN_THUMBL}, "L3", PadPart::LeftStick},
    {svc::EvdevCode{BTN_THUMBR}, "R3", PadPart::RightStick},
    {svc::EvdevCode{BTN_DPAD_UP}, "D-pad up", PadPart::DpadUp},
    {svc::EvdevCode{BTN_DPAD_DOWN}, "D-pad down", PadPart::DpadDown},
    {svc::EvdevCode{BTN_DPAD_LEFT}, "D-pad left", PadPart::DpadLeft},
    {svc::EvdevCode{BTN_DPAD_RIGHT}, "D-pad right", PadPart::DpadRight},
    {svc::EvdevCode{BTN_TRIGGER_HAPPY1}, "Extra 1"},
    {svc::EvdevCode{BTN_TRIGGER_HAPPY2}, "Extra 2"},
    {svc::EvdevCode{BTN_TRIGGER_HAPPY3}, "Extra 3"},
    {svc::EvdevCode{BTN_TRIGGER_HAPPY4}, "Extra 4"},
};

struct AxisName {
    svc::EvdevCode axis;
    std::string_view name;
    PadPart minus = PadPart::None;
    PadPart plus = PadPart::None;
};

constexpr AxisName kAxes[] = {
    {svc::EvdevCode{ABS_X}, "Left X", PadPart::LeftStick, PadPart::LeftStick},
    {svc::EvdevCode{ABS_Y}, "Left Y", PadPart::LeftStick, PadPart::LeftStick},
    {svc::EvdevCode{ABS_Z}, "L2 axis", PadPart::L2, PadPart::L2},
    {svc::EvdevCode{ABS_RX}, "Right X", PadPart::RightStick, PadPart::RightStick},
    {svc::EvdevCode{ABS_RY}, "Right Y", PadPart::RightStick, PadPart::RightStick},
    {svc::EvdevCode{ABS_RZ}, "R2 axis", PadPart::R2, PadPart::R2},
    {svc::EvdevCode{ABS_THROTTLE}, "Throttle"},
    {svc::EvdevCode{ABS_RUDDER}, "Rudder"},
    {svc::EvdevCode{ABS_WHEEL}, "Wheel"},
    {svc::EvdevCode{ABS_GAS}, "Gas"},
    {svc::EvdevCode{ABS_BRAKE}, "Brake"},
    {svc::EvdevCode{ABS_HAT0X}, "Hat X", PadPart::DpadLeft, PadPart::DpadRight},
    {svc::EvdevCode{ABS_HAT0Y}, "Hat Y", PadPart::DpadUp, PadPart::DpadDown},
};

FixedStr<24, StrFit::Clip> hex_label(std::string_view prefix, svc::EvdevCode code) noexcept {
    FixedStr<24, StrFit::Clip> out{};
    (void)out.assign(prefix);
    (void)out.append(" 0x");
    (void)out.append(code.text().c_str());
    return out;
}

}

std::string_view input_code_name(svc::EvdevCode code) noexcept {
    for (const CodeName& row : kCodes) {
        if (row.code == code)
            return row.name;
    }
    return {};
}

FixedStr<24, StrFit::Clip> input_code_label(svc::EvdevCode code) noexcept {
    FixedStr<24, StrFit::Clip> out{};
    const std::string_view name = input_code_name(code);
    if (!name.empty()) {
        (void)out.assign(name);
        return out;
    }

    for (const AxisName& row : kAxes) {
        const bool minus = code == row.axis.key_emu_min();
        if (!minus && code != row.axis.key_emu_max())
            continue;
        (void)out.assign(row.name);
        (void)out.append(minus ? " -" : " +");
        return out;
    }
    return hex_label("Button", code);
}

std::string_view input_axis_name(svc::EvdevCode axis) noexcept {
    for (const AxisName& row : kAxes) {
        if (row.axis == axis)
            return row.name;
    }
    return {};
}

FixedStr<24, StrFit::Clip> input_axis_label(svc::EvdevCode axis) noexcept {
    const std::string_view name = input_axis_name(axis);
    if (name.empty())
        return hex_label("Axis", axis);
    FixedStr<24, StrFit::Clip> out{};
    (void)out.assign(name);
    return out;
}

PadPart input_code_part(svc::EvdevCode code) noexcept {
    for (const CodeName& row : kCodes) {
        if (row.code == code)
            return row.part;
    }
    for (const AxisName& row : kAxes) {
        if (code == row.axis.key_emu_min())
            return row.minus;
        if (code == row.axis.key_emu_max())
            return row.plus;
    }
    return PadPart::None;
}

}
