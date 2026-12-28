// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/led_path.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <system_error>

#include "infra/error.h"
#include "os/small_file.h"

namespace mister::svc::input {

namespace {

constexpr std::string_view kBrightness = "/brightness";

}

std::optional<LedPath> LedPath::of(const Device& device) noexcept {
    const std::size_t cut = device.sysfs.find("/input/");
    if (cut == std::string_view::npos)
        return std::nullopt;
    const std::string_view parent = device.sysfs.substr(0, cut);
    const std::size_t slash = parent.rfind('/');
    if (slash == std::string_view::npos)
        return std::nullopt;
    LedPath out{};
    if (!out.directory_.assign(device.sys_root)
        || !out.directory_.append(parent)
        || !out.directory_.append("/leds"))
        return std::nullopt;
    return out.beside(parent.substr(slash + 1));
}

std::optional<LedPath> LedPath::beside(std::string_view stem) const noexcept {
    LedPath out{};
    out.directory_ = directory_;
    if (!out.base_.assign(directory_.view()) || !out.base_.append("/") || !out.base_.append(stem))
        return std::nullopt;
    return out;
}

std::optional<infra::PathText> LedPath::path_of_(const Attribute& attribute) const noexcept {
    infra::PathText path = base_;
    if (!path.append(attribute.led) || !path.append(attribute.file))
        return std::nullopt;
    return path;
}

bool LedPath::put(const Attribute& attribute, std::string_view text) const noexcept {
    const std::optional<infra::PathText> path = path_of_(attribute);
    return path && os::write_small_file(path->c_str(), text).has_value();
}

bool LedPath::set(std::string_view led, LedLevel level) const noexcept {
    return put({.led = led, .file = kBrightness}, level.text().view());
}

std::optional<LedLevel> LedPath::get(std::string_view led) const noexcept {
    const std::optional<infra::PathText> path = path_of_({.led = led, .file = kBrightness});
    if (!path)
        return std::nullopt;
    std::array<char, 8> buf{};
    const auto text = os::read_small_file(path->c_str(), buf);
    if (!text)
        return std::nullopt;
    LedLevel level{};
    const auto end = text->data() + text->size();
    if (std::from_chars(text->data(), end, level.v).ec != std::errc{})
        return std::nullopt;
    return level;
}

}
