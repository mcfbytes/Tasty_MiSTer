// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_names_load.h"

#include <bit>
#include <cstddef>
#include <string>
#include <string_view>

#include "proto/types.h"
#include "svc/read_bounded.h"

namespace mister::app {

namespace {

constexpr std::string_view kNamesFile = "names.txt";
constexpr proto::FileSize kNamesCap{1024U * 1024U};

}

std::optional<svc::CoreNames> load_core_names(const svc::Vfs& files) {
    const auto bytes = svc::read_bounded(files, kNamesFile, kNamesCap);
    if (!bytes || bytes->empty())
        return std::nullopt;
    std::string text;
    text.reserve(bytes->size());
    for (const std::byte b : *bytes)
        text.push_back(std::bit_cast<char>(std::to_integer<unsigned char>(b)));
    return svc::CoreNames::parse(text);
}

}
