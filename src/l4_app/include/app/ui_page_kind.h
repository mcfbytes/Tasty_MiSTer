// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"

namespace mister::app {

enum class UiPageKind : std::uint8_t {
    None,
    Main,
    System,
    CoreSettings,
    FileBrowser,
    Recents,
    Cheats,
    Settings,
    InputSetup,
    Info,
    Confirm,
    Console,
    Other,
    kCount,
};

struct UiPageKindRow {
    UiPageKind kind;
    std::string_view name;
};

inline constexpr auto kUiPageKinds = std::to_array<UiPageKindRow>({
    {UiPageKind::None, "none"},
    {UiPageKind::Main, "main"},
    {UiPageKind::System, "system"},
    {UiPageKind::CoreSettings, "core_settings"},
    {UiPageKind::FileBrowser, "file_browser"},
    {UiPageKind::Recents, "recents"},
    {UiPageKind::Cheats, "cheats"},
    {UiPageKind::Settings, "settings"},
    {UiPageKind::InputSetup, "input_setup"},
    {UiPageKind::Info, "info"},
    {UiPageKind::Confirm, "confirm"},
    {UiPageKind::Console, "console"},
    {UiPageKind::Other, "other"},
});
static_assert(infra::rows_are_ordinal(kUiPageKinds, &UiPageKindRow::kind));

[[nodiscard]] constexpr std::string_view name(UiPageKind kind) noexcept {
    return kUiPageKinds[infra::ordinal(kind)].name;
}

enum class UiKeyOwner : std::uint8_t { Menu, Console };

[[nodiscard]] constexpr std::string_view name(UiKeyOwner owner) noexcept {
    return owner == UiKeyOwner::Console ? "console" : "menu";
}

}
