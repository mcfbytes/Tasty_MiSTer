// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "cores/mailbox_servant.h"
#include "cores/save_owners.h"
#include "cores/servant_grant.h"
#include "cores/servant_id.h"

namespace mister::cores {

using MakeMailboxServant = std::unique_ptr<IMailboxServant> (*)(const ServantGrant&);

enum class ServantTie : std::uint8_t { Companion, Machine, Core };

struct MailboxServantRow {
    ServantId id = ServantId::None;
    MakeMailboxServant make = nullptr;
    ServantTie tie = ServantTie::Companion;

    std::optional<SaveOwnersRow> save_owners{};

    [[nodiscard]] constexpr bool declared() const noexcept { return make != nullptr; }
};

}
