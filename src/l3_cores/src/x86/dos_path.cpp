// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/dos_path.h"

#include <algorithm>
#include <cstddef>

namespace mister::cores::x86 {

DosPath DosPath::of(std::string_view guest_name) {
    constexpr std::string_view kSeparators = "\\/";
    const std::size_t colon = guest_name.find(':');
    std::string_view rest = colon == std::string_view::npos ? guest_name
                                                            : guest_name.substr(colon + 1);
    DosPath out;
    while (!rest.empty()) {
        const std::size_t end = std::min(rest.find_first_of(kSeparators), rest.size());
        const std::string_view part = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        if (part.empty() || part == ".")
            continue;
        if (part != "..") {
            out.parts_.emplace_back(part);
            continue;
        }
        if (out.parts_.empty()) {
            out.leaves_share_ = true;
            return out;
        }
        out.parts_.pop_back();
    }
    return out;
}

}
