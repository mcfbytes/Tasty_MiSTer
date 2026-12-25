// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include "infra/prelude.h"
#include "proto/capture_tag.h"
#include "proto/link/capture_frame.h"
#include "proto/link/capture_tally.h"

namespace mister::proto::link {

class IReplySource {
public:
    virtual ~IReplySource() = default;

    [[nodiscard]] virtual std::optional<CaptureTag> open() noexcept = 0;

    [[nodiscard]] virtual bool take(
        const CaptureFrame& asked,
        std::span<std::byte> into
    ) noexcept = 0;
    [[nodiscard]] virtual const CaptureTally& tally() const noexcept = 0;

protected:
    IReplySource() = default;
    IReplySource(const IReplySource&) = default;
    IReplySource& operator=(const IReplySource&) = default;
};

}
