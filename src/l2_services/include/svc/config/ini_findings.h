// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "svc/config/ini_document.h"
#include "svc/config/ini_line_no.h"
#include "svc/config/ini_scope.h"
#include "svc/config/setting_id.h"

namespace mister::svc {

struct IniFinding {
    enum class Kind : std::uint8_t {
        BeforeFirstSection,
        OutOfPlace,
        ShadowsGlobal,
        RepeatedInGlobal,
        kCount,
    };
    Kind kind = Kind::kCount;
    std::byte pad_{};
    IniLineNo line{};
    SettingId key = SettingId::kCount;
    std::byte pad_key_[3]{};
    IniCoreName section{};
};

inline constexpr std::size_t kMaxIniFindings = 16;

struct IniFindings {
    std::array<IniFinding, kMaxIniFindings> rows{};
    std::uint8_t dropped = 0;

    [[nodiscard]] constexpr std::span<const IniFinding> kept() const noexcept {
        const auto end = std::ranges::find(rows, IniFinding::Kind::kCount, &IniFinding::kind);
        return std::span<const IniFinding>(rows.begin(), end);
    }
};

[[nodiscard]] IniFindings ini_findings(const IniDocument& doc);

}
