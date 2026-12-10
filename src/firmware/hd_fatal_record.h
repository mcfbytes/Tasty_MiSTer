// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/hd/hd_renderer_fault.h"
#include "infra/json_out.h"
#include "infra/opt_ref.h"
#include "record_ctx.h"

namespace mister::fw {

struct HdFatalRecord {
    static constexpr infra::JsonName kKey{"hd_fatal"};
    using View = app::hd::HdFatal;
    infra::OptRef<const app::hd::HdFatalCell> cell{};

    [[nodiscard]] std::optional<View> sample(const RecordCtx&) const noexcept {
        return sample_published(cell);
    }
};

}
