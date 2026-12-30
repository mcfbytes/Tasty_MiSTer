// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "cores/minimig/cd_bridge.h"
#include "infra/byte_count.h"
#include "proto/disk_act.h"
#include "proto/disk_address.h"
#include "proto/types.h"
#include "svc/disc/track.h"

namespace mister::cores::minimig::cd_bus {

using BulkBytes = std::span<std::byte, proto::kDiskSlotBytes>;
using NotBefore = proto::DiskAct::NotBefore;

static_assert(proto::kDiskFrameBytes == svc::disc::kRawFrameBytes);

[[nodiscard]] inline proto::DiskAct write_bytes(
    proto::DiskAddress at,
    std::span<const std::byte> bytes,
    BulkBytes bulk
) noexcept {
    std::ranges::copy(bytes, bulk.begin());
    return proto::DiskAct::out(cd_bridge::kWrite, infra::ByteCount{bytes.size()})
        .widened()
        .at(at)
        .confirming();
}

[[nodiscard]] inline proto::DiskAct write_words(
    proto::DiskAddress at,
    std::span<const std::byte> bytes,
    BulkBytes bulk
) noexcept {
    std::ranges::copy(bytes, bulk.begin());
    return proto::DiskAct::out(cd_bridge::kWrite, infra::ByteCount{bytes.size()})
        .at(at)
        .confirming();
}

[[nodiscard]] inline proto::DiskAct read_bytes(proto::DiskAddress at, infra::ByteCount n) noexcept {
    return proto::DiskAct::in(cd_bridge::kRead, n).widened().at(at);
}

[[nodiscard]] inline proto::DiskAct wait_until(NotBefore at) noexcept {
    return proto::DiskAct::hold(at);
}

}
