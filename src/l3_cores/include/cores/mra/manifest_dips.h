// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>

#include "cores/core_manifest.h"
#include "cores/mra/switch_table.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "svc/vfs.h"

namespace mister::cores::mra {

struct ManifestDips {
    SwitchTable switches{};
    std::string dip_name;
};

[[nodiscard]] Ex<std::optional<ManifestDips>> read_manifest_dips(
    const CoreManifest& manifest,
    const svc::Vfs& vfs
);

}
