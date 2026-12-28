// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/dos_name83.h"

#include <algorithm>
#include <cstring>

namespace mister::cores::x86 {

namespace {

constexpr std::string_view kBlank{&Name83::kPad, 1};

[[nodiscard]] bool is_dots(std::string_view name) noexcept {
    return name == "." || name == "..";
}

[[nodiscard]] Name83::Parts split_at(std::string_view name, std::size_t dot) noexcept {
    if (dot == std::string_view::npos)
        return {.base = name};
    return {.base = name.substr(0, dot), .ext = name.substr(dot + 1)};
}

[[nodiscard]] bool fits(Name83::Parts parts) noexcept {
    return parts.base.size() <= Name83::kNameBytes && parts.ext.size() <= Name83::kExtBytes;
}

}

Name83 Name83::spelled(Parts parts) noexcept {
    Name83 out{};
    out.text.fill(kPad);
    std::ranges::transform(parts.base.substr(0, kNameBytes), out.text.begin(), infra::ascii_upper);
    std::ranges::transform(
        parts.ext.substr(0, kExtBytes),
        out.text.begin() + kNameBytes,
        infra::ascii_upper
    );
    return out;
}

std::optional<Name83> Name83::exact(std::string_view host_name) noexcept {
    const std::size_t dot = host_name.rfind('.');
    const Parts parts = split_at(host_name, dot);
    if (parts.base.empty() || !fits(parts))
        return std::nullopt;
    if (dot != std::string_view::npos && parts.ext.empty())
        return std::nullopt;
    if (!std::ranges::all_of(parts.base, takes) || !std::ranges::all_of(parts.ext, takes)) {
        return std::nullopt;
    }
    return spelled(parts);
}

std::optional<Name83> Name83::asked(std::string_view guest_name) noexcept {
    if (guest_name.empty())
        return std::nullopt;
    if (is_dots(guest_name))
        return spelled({.base = guest_name});
    const Parts parts = split_at(guest_name, guest_name.find('.'));
    if (!fits(parts) || parts.ext.contains('.'))
        return std::nullopt;
    return spelled(parts);
}

Name83 Name83::echoed(std::string_view guest_name) noexcept {
    if (const std::optional<Name83> name = asked(guest_name))
        return *name;
    Name83 out{};
    out.text.fill(kPad);
    std::ranges::copy(guest_name.substr(0, kNameBytes), out.text.begin());
    return out;
}

std::string Name83::dotted() const {
    const std::string_view base = infra::trim_end_matches(view().substr(0, kNameBytes), kBlank);
    const std::string_view ext = infra::trim_end_matches(view().substr(kNameBytes), kBlank);
    std::string out{base};
    if (!ext.empty())
        out.append(".").append(ext);
    return out;
}

void Name83::store(std::span<std::byte, kBytes> out) const noexcept {
    std::memcpy(out.data(), text.data(), text.size());
}

}
