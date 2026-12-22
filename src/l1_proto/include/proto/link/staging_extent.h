// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/reg_word.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/types.h"
#include "proto/stage_table.h"

namespace mister::proto::link {

struct StagingExtent {

    struct Words {
        hal::RegWord base{};
        hal::RegWord size{};
    };

    hal::FabricAddr base{};
    os::FileSize size{};

    [[nodiscard]] static Ex<StagingExtent> declared(
        hal::FabricAddr base,
        os::FileSize size
    ) noexcept {
        constexpr os::FileSize kLeast = StageTable::EntryCount{1}.table_bytes().advance(
            os::FileSize{1}
        );
        if (!base.dword_aligned())
            return std::unexpected(base.refusal(Errc::bad_format, ERR_SITE()));
        const std::optional<hal::FabricBytes> bytes = hal::FabricBytes::of(size);
        if (size < kLeast || !bytes)
            return std::unexpected(size.refusal(Errc::bad_format, ERR_SITE()));
        if (*bytes - hal::FabricBytes{1} > base.headroom())
            return std::unexpected(base.refusal(Errc::aperture_range, ERR_SITE()));
        return StagingExtent{.base = base, .size = size};
    }

    [[nodiscard]] static Ex<StagingExtent> read(Words w) noexcept {
        return declared(hal::FabricAddr::of(w.base), hal::FabricBytes::of(w.size).file_size());
    }

    friend constexpr bool operator==(const StagingExtent&, const StagingExtent&) = default;
};

}
