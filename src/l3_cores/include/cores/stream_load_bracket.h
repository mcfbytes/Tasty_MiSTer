// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "cores/stream_load.h"
#include "cores/stream_load_end.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/image_bracket.h"
#include "proto/image_sink.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::cores {

class StreamLoadBracket {
    TASTY_SEAT_RESIDENT(RT);

public:
    [[nodiscard]] static Ex<StreamLoadBracket> open(
        proto::link::Wire& wire,
        IStreamLoad& core,
        proto::IImageSink& sink,
        const StreamAsk& ask,
        StreamLoadKind kind = StreamLoadKind::Stream,
        std::uint32_t length = 0
    );

    StreamLoadBracket(StreamLoadBracket&& o) noexcept = default;
    StreamLoadBracket& operator=(StreamLoadBracket&&) = delete;
    StreamLoadBracket(const StreamLoadBracket&) = delete;
    StreamLoadBracket& operator=(const StreamLoadBracket&) = delete;

    [[nodiscard]] Ex<std::span<const std::uint8_t>> write_taken(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> piece
    );

    [[nodiscard]] StreamLoadEnd close(
        proto::link::Wire& wire,
        proto::IImageSink& sink,
        proto::FileSize bytes,
        svc::Crc32 crc
    ) noexcept;

    [[nodiscard]] StreamLoadEnd cut(proto::link::Wire& wire, proto::IImageSink& sink) noexcept;

    [[nodiscard]] StreamLoadKind kind() const noexcept { return kind_; }

private:
    StreamLoadBracket(
        proto::FioIndexByte index,
        StreamLoadKind kind,
        proto::ImageBracket&& b
    ) noexcept
        : index_(index),
          kind_(kind),
          bracket_(std::move(b)) {}

    proto::FioIndexByte index_;
    StreamLoadKind kind_;
    proto::ImageBracket bracket_;
};

}
