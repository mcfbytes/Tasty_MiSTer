// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "cores/host_services.h"
#include "cores/mailbox_rows.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/mailbox_programme.h"

namespace mister::cores {

class MailboxCarriage final : public IMailboxRows {
    TASTY_SEAT_RESIDENT(RT);

public:
    MailboxCarriage(
        IMailboxPort& port,
        const os::IClock& clock,
        proto::MailboxProgramme programme
    ) noexcept
        : port_(port),
          clock_(clock),
          programme_(programme) {}

    [[nodiscard]] static std::optional<MailboxCarriage> granted(
        const HostServices& h,
        proto::MailboxProgramme programme
    ) noexcept {
        if (!h.mailbox)
            return std::nullopt;
        return std::optional<MailboxCarriage>{std::in_place, *h.mailbox, h.clock, programme};
    }

    void service_mailbox_tick(proto::link::Wire& wire) noexcept override;

private:
    IMailboxPort& port_;
    const os::IClock& clock_;
    proto::MailboxProgramme programme_;
};

[[nodiscard]] inline infra::OptRef<IMailboxRows> mailbox_rows_of(
    std::optional<MailboxCarriage>& carriage
) noexcept {
    if (!carriage)
        return {};
    return infra::OptRef<IMailboxRows>{*carriage};
}

}
