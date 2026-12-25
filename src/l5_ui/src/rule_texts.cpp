// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/rule_texts.h"

#include <linux/input.h>

#include <algorithm>
#include <cstddef>
#include <optional>

#include "infra/decimal_text.h"
#include "infra/hex_text.h"
#include "svc/input/joy_bit.h"
#include "ui/centre_in.h"

namespace mister::ui {

namespace {

using svc::EvdevCode;
using svc::JoyMask;
using svc::input::DeviceIndexMaps;
using svc::input::JoyBit;
using svc::input::SdlNumber;

constexpr std::string_view kGap = "-";
constexpr std::string_view kUnknown = "??";
constexpr std::string_view kNoButton = "(None)";
constexpr std::size_t kDirections = 4;

constexpr svc::EvdevRun kHatAxes{EvdevCode{ABS_HAT0X}, EvdevCode{ABS_HAT3Y}};

std::string axis_end_text(EvdevCode code, EvdevCode axis, const DeviceIndexMaps& numbering) {
    const bool max = code == axis.key_emu_max();
    if (const std::optional<std::size_t> place = kHatAxes.place_of(axis)) {
        const bool vertical = *place % 2 != 0;
        const std::string_view end = vertical ? (max ? "4" : "1") : (max ? "2" : "8");
        std::string out = std::string{"h"} + infra::DecimalText{*place / 2}.c_str() + ".";
        return out += end;
    }
    const std::optional<SdlNumber> n = numbering.axis_number(axis);
    if (!n)
        return std::string{kUnknown};
    return std::string{max ? "+a" : "-a"} + n->text().c_str();
}

std::string code_text(EvdevCode code, const DeviceIndexMaps& numbering) {
    if (code.is_key())
        return std::string{"k"} + code.text().c_str();
    if (const std::optional<EvdevCode> axis = code.emu_axis())
        return axis_end_text(code, *axis, numbering);
    const std::optional<SdlNumber> n = numbering.button_number(code);
    return n ? std::string{"b"} + n->text().c_str() : std::string{kUnknown};
}

std::vector<std::size_t> held_numbers(JoyMask held) {
    std::vector<std::size_t> out;
    for (std::size_t n = 0; const std::optional<JoyBit> bit = JoyBit::of(n); ++n)
        if (held.any(bit->mask()))
            out.push_back(n);
    return out;
}

constexpr std::size_t kBoxColumns = 27;
constexpr char kBoxSide = '\x83';
constexpr char kBoxEdge = '\x81';

}

std::string rule_codes_text(std::span<const EvdevCode> codes, const DeviceIndexMaps& numbering) {
    std::string out;
    for (const EvdevCode code : codes) {
        if (code.is_unset())
            break;
        out += out.empty() ? '[' : ',';
        out += code_text(code, numbering);
    }
    if (!out.empty())
        out += ']';
    return out;
}

std::string centred_codes_text(std::span<const EvdevCode> codes, const DeviceIndexMaps& numbering) {
    constexpr std::size_t kColumns = 28;
    const std::string text = rule_codes_text(codes, numbering);
    if (text.empty())
        return text;
    return std::string(CentreIn{kColumns}.before(text.size()), ' ') + text;
}

CoreButtonNames::CoreButtonNames(std::string_view j_names)
    : names_(build_joymap_prompts(MapScope::Core, j_names)) {

    if (j_names.empty() || j_names.front() == ',')
        names_.resize(kDirections);
    constexpr std::string_view kDirectionNames[kDirections] = {"Right", "Left", "Down", "Up"};
    for (std::size_t n = 0; n < kDirections; ++n)
        (void)names_[n].name.assign(kDirectionNames[n]);
}

std::vector<CoreButtonNames::Listed> CoreButtonNames::listed() const {
    std::vector<Listed> out;
    for (std::size_t n = 0; n < names_.size(); ++n) {
        const std::optional<JoyBit> bit = JoyBit::of(n);
        if (!bit)
            break;
        if (names_[n].text() != kGap)
            out.push_back({.bit = bit->mask(), .name = names_[n].text()});
    }
    return out;
}

std::string CoreButtonNames::text_of(JoyMask held) const {
    const std::vector<std::size_t> on = held_numbers(held);
    if (on.empty())
        return std::string{kNoButton};
    if (on.size() > 1)
        return std::string{"("} + infra::DecimalText{on.size()}.c_str() + ")";
    const std::size_t n = on.front();
    if (n < names_.size())
        return std::string{names_[n].text()};
    return infra::DecimalText{n - kDirections}.c_str();
}

JoyMask CoreButtonNames::beside(JoyMask held, CycleDir dir) const {
    const std::vector<std::size_t> on = held_numbers(held);
    std::optional<std::size_t> at;
    if (!on.empty())
        at = on.front();
    do {
        if (dir == CycleDir::Next) {
            at = at ? *at + 1 : 0;
        } else {
            at = at && *at != 0 ? *at - 1 : names_.size() - 1;
        }
        if (*at >= names_.size())
            at = 0;
    } while (names_[*at].text() == kGap);
    const std::optional<JoyBit> bit = JoyBit::of(*at);
    return bit ? bit->mask() : held;
}

std::string rule_line_text(
    const svc::input::AdvancedRule& rule,
    const CoreButtonNames& buttons,
    const DeviceIndexMaps& numbering
) {
    const std::string keys = rule_codes_text(rule.outputs, numbering);
    return rule_codes_text(rule.inputs, numbering)
        + "->"
        + (keys.empty() ? buttons.text_of(rule.buttons) : keys);
}

std::string info_box_line(std::string_view text) {
    const std::string_view cut = text.substr(0, kBoxColumns);
    const std::size_t left = CentreIn{kBoxColumns}.before(cut.size());
    std::string out(1, kBoxSide);
    out.append(left, ' ').append(cut).append(kBoxColumns - cut.size() - left, ' ');
    return out += kBoxSide;
}

std::string info_box_top() {
    return "\x80" + std::string(kBoxColumns, kBoxEdge) + "\x82";
}

std::string info_box_bottom() {
    return "\x85" + std::string(kBoxColumns, kBoxEdge) + "\x84";
}

}
