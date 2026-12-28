// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "cores/core.h"
#include "cores/mailbox_carriage.h"
#include "cores/stream_load_host.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/types.h"

namespace mister::cores::snes {

class SnesCore final : public Core {
    TASTY_SEAT_RESIDENT(RT);

public:
    SnesCore(const CoreProfile& p, const HostServices& h);

private:
    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;

    [[nodiscard]] proto::FileSize on_last_tx_bytes() const noexcept override {
        return tx_bytes_of(stream_);
    }

    [[nodiscard]] svc::Crc32 on_last_tx_crc() const noexcept override { return tx_crc_of(stream_); }

    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire& wire,
        IoIndex slot,
        const MountedPath& p
    ) override;

    [[nodiscard]] infra::OptRef<IStreamLoad> on_stream_load() noexcept override {
        return infra::OptRef<IStreamLoad>{stream_};
    }

    [[nodiscard]] infra::OptRef<IMailboxRows> on_mailbox_rows() noexcept override {
        return mailbox_rows_of(mailbox_);
    }

    StreamLoadHost stream_;

    std::optional<MailboxCarriage> mailbox_;
};

}
