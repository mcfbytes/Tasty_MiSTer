// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/card_check.h"

#include <algorithm>
#include <cstddef>

namespace mister::app {
namespace {

std::string_view cut(std::string_view& rest, char sep) noexcept {
    const std::size_t at = std::min(rest.find(sep), rest.size());
    const std::string_view head = rest.substr(0, at);
    rest.remove_prefix(std::min(at + 1, rest.size()));
    return head;
}

}

std::optional<infra::PathText> card_device(
    std::string_view mounts_text,
    std::string_view mount_point
) noexcept {
    std::string_view device{};
    std::string_view type{};
    while (!mounts_text.empty()) {
        std::string_view line = cut(mounts_text, '\n');
        const std::string_view from = cut(line, ' ');
        if (cut(line, ' ') != mount_point)
            continue;
        device = from;
        type = cut(line, ' ');
    }
    infra::PathText out{};
    if (type != "exfat" || device.empty() || !out.assign(device))
        return std::nullopt;
    return out;
}

}
