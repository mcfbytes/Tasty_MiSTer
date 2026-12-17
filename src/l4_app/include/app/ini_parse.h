// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "app/autosave_knobs.h"
#include "app/idle_knobs.h"
#include "app/mra_facts.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/xthread/telemetry.h"
#include "proto/conf_switches.h"
#include "proto/types.h"
#include "svc/config_parser.h"
#include "svc/config_snapshot.h"

namespace mister::svc {
class Vfs;
class IFile;
struct IniCatalog;
}

namespace mister::app {

inline constexpr proto::FileSize kIniCap{1u << 20};

[[nodiscard]] Ex<std::vector<std::byte>> read_ini_whole(const svc::Vfs& vfs, std::string_view name);
[[nodiscard]] Ex<std::vector<std::byte>> read_ini_whole(svc::IFile& file);

using ConfigCell = xthread::Telemetry<svc::ConfigSnapshot, SeatTag::Main>;

[[nodiscard]] std::span<const std::string_view> load_kind_sections(const MraFacts& facts) noexcept;

[[nodiscard]] svc::ConfigSnapshot parse_ini_text(
    std::string_view text,
    const svc::config_parser::PassNames& names,
    const svc::ConfigSnapshot& from
);

[[nodiscard]] svc::ConfigSnapshot parse_ini_for_core(
    const svc::Vfs* vfs,
    const svc::ConfigSnapshot& defaults,
    std::string_view conf_str_name,
    const MraFacts& facts,
    const svc::IniCatalog& ini
);

[[nodiscard]] proto::ConfSwitches conf_switches(const svc::ConfigSnapshot& cfg) noexcept;

[[nodiscard]] proto::ConfSwitches default_conf_switches() noexcept;

[[nodiscard]] IdleKnobs idle_knobs_of(const svc::ConfigSnapshot& cfg) noexcept;

[[nodiscard]] AutosaveKnobs autosave_knobs_of(const svc::ConfigSnapshot& cfg) noexcept;

}
