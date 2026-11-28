// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <fcntl.h>

#include <array>
#include <optional>
#include <span>
#include <string_view>

#include "infra/byte_view.h"
#include "infra/parse_int.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"
#include "os/path_buf.h"
#include "os/small_file.h"
#include "os/types.h"

namespace mister::hal::detail {

[[nodiscard]] inline std::optional<UniqueFd> open_uio_node(os::UioMinor minor) noexcept {
    std::array<char, os::kUioDevPathBuf> path{};
    if (!os::format_path(std::span<char>(path), "/dev/uio%s", minor.text().c_str())) {
        return std::nullopt;
    }
    const int raw = ::open(path.data(), O_RDWR | O_CLOEXEC);
    if (raw < 0)
        return std::nullopt;
    return std::optional<UniqueFd>{UniqueFd{raw}};
}

template <class T>
[[nodiscard]] std::optional<T> uio_map_attr(
    const char* root,
    os::UioMinor minor,
    const char* leaf
) noexcept {
    std::array<char, os::kUioMapAttrPathBuf> path{};
    if (!os::format_path(
            std::span<char>(path),
            "%s/uio%s/maps/map0/%s",
            root,
            minor.text().c_str(),
            leaf
        )) {
        return std::nullopt;
    }
    std::array<char, 32> buf{};
    const auto got = os::read_small_file(path.data(), std::span<char>(buf));
    if (!got || got->empty() || got->size() >= buf.size())
        return std::nullopt;
    std::string_view text = infra::trim_line_end(infra::as_text(*got));

    for (const std::string_view prefix : {std::string_view{"0x"}, std::string_view{"0X"}}) {
        if (text.starts_with(prefix))
            text.remove_prefix(prefix.size());
    }
    return infra::parse_int<T>(text, infra::Radix::Hex);
}

}
