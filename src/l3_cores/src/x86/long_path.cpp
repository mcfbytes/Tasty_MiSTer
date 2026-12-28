// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/long_path.h"

#include <algorithm>
#include <cstddef>

namespace mister::cores::x86 {

LongPath LongPath::of(std::string_view asked) {
    constexpr char kSeparator = '\\';
    constexpr char kHostSeparator = '/';
    LongPath out;
    while (!asked.empty()) {
        const std::size_t end = std::min(asked.find(kSeparator), asked.size());
        const std::string_view part = asked.substr(0, end);
        asked.remove_prefix(std::min(end + 1, asked.size()));
        if (part.empty())
            continue;
        if (part == "." || part == ".." || part.contains(kHostSeparator))
            out.leaves_share_ = true;
        out.parts_.emplace_back(part);
    }
    return out;
}

}
