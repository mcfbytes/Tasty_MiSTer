// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "cores/stream_ask.h"
#include "cores/stream_load_end.h"
#include "infra/fixed_str.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::cores {

class StreamTxRecord {
    TASTY_SEAT_RESIDENT(RT);

public:
    void opened(const StreamAsk& ask) noexcept {
        (void)ext_.assign(infra::suffix_from_last_dot(ask.path));
        bytes_ = {};
        crc_ = {};
    }

    [[nodiscard]] std::string_view ext() const noexcept { return ext_.view(); }

    void closed(const StreamLoadEnd& end) noexcept {
        if (!end.ok)
            return;
        bytes_ = end.bytes;
        crc_ = end.crc;
    }

    [[nodiscard]] proto::FileSize bytes() const noexcept { return bytes_; }

    [[nodiscard]] svc::Crc32 crc() const noexcept { return crc_; }

private:
    FixedStr<8, StrFit::Clip> ext_{};
    proto::FileSize bytes_{};
    svc::Crc32 crc_{};
};

[[nodiscard]] inline proto::FileSize tx_bytes_of(const StreamTxRecord& tx) noexcept {
    return tx.bytes();
}

[[nodiscard]] inline svc::Crc32 tx_crc_of(const StreamTxRecord& tx) noexcept {
    return tx.crc();
}

}
