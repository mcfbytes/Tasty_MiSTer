// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "svc/config/ini_edit.h"
#include "svc/config/ini_stamp.h"
#include "svc/config/setting_source.h"
#include "svc/config_parser.h"

namespace mister::svc {

struct ConfigValues;
class ConfigSnapshot;

class IniDocument {
    TASTY_SEAT_EXEMPT(component);

public:
    enum class LineKind : std::uint8_t {
        Blank,
        Comment,
        Header,
        Include,
        Assignment,
        Unknown,
        BeforeFirst,
    };

    struct Line {
        std::size_t at = 0;
        std::size_t size = 0;
        LineKind kind = LineKind::Blank;
        SettingId key = SettingId::kCount;
    };

    struct Source {
        SettingSource::Kind kind = SettingSource::Kind::Default;
        std::string_view section{};
    };

    [[nodiscard]] static IniDocument of(std::string_view bytes);

    [[nodiscard]] std::string_view text() const noexcept { return text_; }

    [[nodiscard]] std::span<const Line> lines() const noexcept { return lines_; }

    [[nodiscard]] IniStamp stamp() const noexcept;

    [[nodiscard]] std::expected<IniDocument, SettingVerdict> applied(const IniEdit& edit) const;

    [[nodiscard]] Source source_of(SettingId id, const config_parser::PassNames& names) const;

    [[nodiscard]] std::vector<std::string_view> entries(SettingId id, const IniScope& scope) const;

private:
    explicit IniDocument(std::string text);

    std::string text_;
    std::vector<Line> lines_;
};

[[nodiscard]] std::expected<SettingValueText, SettingVerdict> ini_value_text(
    SettingId id,
    const SettingValue& value
);

[[nodiscard]] bool reads_alike(SettingId id, const ConfigValues& a, const ConfigValues& b) noexcept;
[[nodiscard]] bool reads_alike(
    SettingId id,
    const ConfigSnapshot& a,
    const ConfigSnapshot& b
) noexcept;

}
