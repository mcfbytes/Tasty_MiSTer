// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include "proto/types.h"
#include "svc/file.h"

namespace mister::cores {

struct BracketImage {
    std::unique_ptr<svc::IFile> file;
    proto::FileSize size{};
};

using BracketSource = std::variant<std::vector<std::uint8_t>, BracketImage>;
static_assert(std::variant_size_v<BracketSource> == 2);

struct SendBracket {
    proto::WideIoIndex index{};
    BracketSource source{};
    std::uint32_t aux = 0;
};

}
