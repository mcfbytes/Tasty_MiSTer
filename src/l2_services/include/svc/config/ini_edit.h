// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "svc/config/ini_scope.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"

namespace mister::svc {

struct IniEdit {
    SettingId id = SettingId::kCount;
    std::uint8_t pad_[3]{};
    IniScope scope{};
    SettingEdit edit{};
    friend constexpr bool operator==(const IniEdit&, const IniEdit&) = default;
};

static_assert(std::is_trivially_copyable_v<IniEdit>);
static_assert(std::has_unique_object_representations_v<IniEdit>);
static_assert(sizeof(IniEdit) == 1128 && alignof(IniEdit) == 4, "1 + 3 + 84 + 1040");

enum class SettingVerdict : std::uint8_t {
    Written,
    WrittenShadowed,
    Unchanged,
    RefusedStale,
    RefusedVerify,
    RefusedRange,
    RefusedUnwired,
    RefusedScope,
    WriteFailed,
    kCount,
};

}
