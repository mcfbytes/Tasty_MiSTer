// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/core.h"
#include "cores/save_channel.h"
#include "cores/slot_servants.h"
#include "infra/opt_ref.h"
#include "proto/block_backing.h"
#include "proto/block_roles.h"
#include "proto/image_source.h"

namespace mister::app {

class CoreBlockRoles final : public proto::IBlockRoles {
    TASTY_SEAT_RESIDENT(RT);

public:
    CoreBlockRoles(
        infra::OptRef<cores::Core> core,
        infra::OptRef<proto::IImageSource> session
    ) noexcept
        : core_(core),
          session_(session) {}

    [[nodiscard]] proto::BlockBacking resolve(proto::SlotServer kind) noexcept override {
        TASTY_SEAT_BODY(CoreBlockRoles);
        if (!core_.has_value())
            return proto::BlockBacking::session(session_);
        switch (kind) {
            case proto::SlotServer::CoreBlock:
                if (const auto block_server = core_->block_server())
                    return proto::BlockBacking::core_block(block_server);
                return proto::BlockBacking::session(session_);
            case proto::SlotServer::CoreDescriptor:
                if (const auto channel = core_->save_channel())
                    return proto::BlockBacking::core_descriptor(
                        infra::OptRef<proto::IImageSource>{channel->descriptor()}
                    );
                return proto::BlockBacking::session(session_);
            case proto::SlotServer::CoreWindow:
                if (const auto servants = core_->slot_servants())
                    return proto::BlockBacking::core_window(
                        infra::OptRef<const proto::IWindowGeometry>{servants->window_geometry()},
                        session_
                    );
                return proto::BlockBacking::session(session_);
            case proto::SlotServer::Session:
            case proto::SlotServer::kCount:
                break;
        }
        return proto::BlockBacking::session(session_);
    }

private:
    infra::OptRef<cores::Core> core_;
    infra::OptRef<proto::IImageSource> session_;
};

}
