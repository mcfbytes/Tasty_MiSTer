// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "cores/core.h"
#include "cores/mailbox_carriage.h"
#include "cores/msx/msx_save_frame.h"
#include "cores/stream_load.h"
#include "cores/stream_load_host.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::cores::msx {

class MsxCore final : public Core {
    TASTY_SEAT_RESIDENT(RT);

public:
    MsxCore(const CoreProfile& p, const HostServices& h)
        : Core(p, h),
          mailbox_(MailboxCarriage::granted(h, kMsxMailbox)) {}

private:
    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire&, const CoreAdopt&) override { return {}; }

    proto::FileSize on_last_tx_bytes() const noexcept override { return tx_bytes_of(stream_); }

    svc::Crc32 on_last_tx_crc() const noexcept override { return tx_crc_of(stream_); }

    [[nodiscard]] infra::OptRef<IStreamLoad> on_stream_load() noexcept override {
        return infra::OptRef<IStreamLoad>{stream_};
    }

    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire&,
        IoIndex slot,
        const MountedPath& p
    ) override {
        return stream_.mount(slot, p);
    }

    [[nodiscard]] infra::OptRef<IMailboxRows> on_mailbox_rows() noexcept override {
        return mailbox_rows_of(mailbox_);
    }

    StreamLoadHost stream_;
    std::optional<MailboxCarriage> mailbox_;
};

}
