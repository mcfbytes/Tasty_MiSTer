// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_init.h"

#include "infra/prelude.h"
#include "proto/link/core_session.h"

namespace mister::app {

[[nodiscard]] Ex<void> init_reset_video_geometry(proto::link::Wire&, CoreInitContext& ctx) {
    ctx.host.reset_video_geometry();
    return {};
}

[[nodiscard]] Ex<void> init_bind_video_prelude(proto::link::Wire&, CoreInitContext& ctx) {
    ctx.host.bind_video_prelude();
    return {};
}

[[nodiscard]] Ex<void> init_flush_status(proto::link::Wire& wire, CoreInitContext& ctx) {
    return ctx.session.flush_status(wire);
}

[[nodiscard]] Ex<void> init_publish_identity(proto::link::Wire&, CoreInitContext& ctx) {
    ctx.host.publish_core_identity();
    return {};
}

namespace {

[[nodiscard]] Ex<void> walk(
    proto::link::Wire& wire,
    CoreInitContext& ctx,
    std::span<const CoreInitStep> rows
) {
    const CoreTypeMask dialect = cores::dialect_bit(ctx.session.type());
    for (const CoreInitStep& step : rows) {
        if (step.fn == nullptr)
            continue;
        if (!cores::applies(step.applies_to, dialect))
            continue;
        Ex<void> r = step.fn(wire, ctx);
        if (!r && step.on_error == OnError::Fail)
            return r;
        (void)r;
    }
    return {};
}

}

[[nodiscard]] Ex<void> run_core_init(
    proto::link::Wire& wire,
    CoreInitContext& ctx,
    std::span<const CoreInitStep> additions
) {
    if (auto r = walk(wire, ctx, kCoreInitBase); !r)
        return r;
    return walk(wire, ctx, additions);
}

}
