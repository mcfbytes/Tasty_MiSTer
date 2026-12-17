// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hd/hd_crumb.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "infra/ascii.h"
#include "infra/prelude.h"
#include "infra/utf8.h"

namespace mister::app::hd {
namespace {

constexpr std::string_view kSeparator = " \u203A ";

std::string upper_text(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char ch : s)
        out.push_back(infra::ascii_upper(ch));
    return out;
}

}

FixedStr<48, StrFit::Clip> hd_crumb(std::string_view core_name, std::string_view title) {
    constexpr std::size_t kCapacity = FixedStr<48, StrFit::Clip>::kCapacity;
    FixedStr<48, StrFit::Clip> out;
    if (core_name.empty())
        core_name = "CORE";
    std::string tail(kSeparator);
    tail += upper_text(title);
    std::string_view head;
    if (tail.size() < kCapacity)
        head = infra::utf8_prefix(core_name, kCapacity - tail.size());
    std::string text = upper_text(head);
    text += tail;
    (void)out.assign(text);
    return out;
}

std::string_view hd_crumb_core(std::string_view crumb) noexcept {
    const std::size_t cut = crumb.find(kSeparator);
    return cut == std::string_view::npos ? crumb : crumb.substr(0, cut);
}

}
