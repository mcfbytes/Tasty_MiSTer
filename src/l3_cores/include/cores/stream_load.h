// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "cores/stream_ask.h"
#include "cores/stream_load_end.h"
#include "cores/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/session_params.h"

namespace mister::proto::link {
class Wire;
}

namespace mister::cores {

enum class StreamLoadKind : std::uint8_t { Stream, Window };

class IStreamLoad {
public:
    [[nodiscard]] virtual Ex<proto::SessionParams> stream_opening(const StreamAsk& ask) = 0;

    virtual void stream_closed(proto::link::Wire& wire, const StreamLoadEnd& end) noexcept = 0;

protected:
    IStreamLoad() = default;
    ~IStreamLoad() = default;
    IStreamLoad(const IStreamLoad&) = default;
    IStreamLoad& operator=(const IStreamLoad&) = default;
};

}
