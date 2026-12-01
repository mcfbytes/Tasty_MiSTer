// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/lw_sys_window.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/map_length.h"
#include "proto/axi_lw_decl.h"
#include "proto/dir_entry_kind.h"

namespace mister::app {

class ILwReach {
public:
    virtual ~ILwReach() = default;
    ILwReach() = default;
    ILwReach(const ILwReach&) = delete;
    ILwReach& operator=(const ILwReach&) = delete;

    [[nodiscard]] virtual Ex<hal::LwSysWindow> discover(const proto::AxiLwDecl& decl) = 0;

    [[nodiscard]] virtual bool serves(proto::DirEntryKind kind) const noexcept = 0;
};

[[nodiscard]] std::optional<Error> outside_reach(
    os::MapLength reach,
    const proto::AxiLwDecl& decl
) noexcept;

}
