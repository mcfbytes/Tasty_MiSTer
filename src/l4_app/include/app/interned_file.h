// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "app/path_text.h"
#include "app/types.h"
#include "hal/types.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::app {

struct InternedFile {
    TASTY_SEAT_MEDIATOR(Any, Any);
    static constexpr bool kResetOnReap = true;

    InternedFile() = default;
    explicit InternedFile(const InternedFile&) = default;
    InternedFile& operator=(const InternedFile&) = delete;
    InternedFile(InternedFile&&) = default;
    InternedFile& operator=(InternedFile&&) = default;
    ~InternedFile() = default;

    static constexpr std::uint16_t kRecycleSlots = 15;
    static constexpr std::uint16_t kNone = 0;

    static constexpr std::uint16_t kMaxLiveFiles = 14;

    static constexpr std::uint16_t kHeldOps = 1;

    static constexpr std::size_t kPieceBytes = 1024u * 1024u;

    std::vector<std::uint8_t> bytes{};
    FixedStr<8, StrFit::Reject> ext{};
    PathText path{};
    hal::FabricAddr load_addr{};
    proto::FileSize size_bytes{};
    proto::FileOffset offset{};
    svc::Crc32 crc{};
    proto::FileId save{};
    std::uint32_t aux = 0;
    ContentEdge edge = ContentEdge::Content;

    bool remounts_saves = false;
};

static_assert(
    !std::is_convertible_v<const InternedFile&, InternedFile>,
    "a copy allocates: it is spelled out, never made by a pass or an assignment"
);
static_assert(std::is_nothrow_move_assignable_v<InternedFile>, "a slot is reset in place");

}
