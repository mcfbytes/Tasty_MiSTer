// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "hal/rbf_digest.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/types.h"

namespace mister::hal {

class ISourceImage {
public:
    virtual ~ISourceImage() = default;
    ISourceImage() = default;
    ISourceImage(const ISourceImage&) = delete;
    ISourceImage& operator=(const ISourceImage&) = delete;

    [[nodiscard]] virtual Ex<std::span<std::byte>> read_at(
        os::SeekOffset at,
        std::span<std::byte> into
    ) = 0;

    [[nodiscard]] virtual Ex<std::span<std::byte>> read_manifest(std::span<std::byte> into) = 0;

    [[nodiscard]] virtual Ex<RbfDigest> digest() = 0;
};

}
