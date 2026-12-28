// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>
#include <string_view>

#include "cores/mailbox_servant.h"
#include "cores/save_owners.h"
#include "cores/servant_posts.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "proto/mailbox_act.h"
#include "proto/mailbox_result.h"
#include "proto/mailbox_select.h"
#include "proto/user_io/poll_frame.h"

namespace mister::cores::msx {

class MsxSaveServant final : public IMailboxServant {
    TASTY_SEAT_RESIDENT(Pcm);

public:
    struct Wiring {
        const os::IClock& clock;
        ServantPosts posts{};
    };

    static constexpr std::chrono::milliseconds kReadAgain{100};

    explicit MsxSaveServant(const Wiring& w) noexcept : clock_(w.clock), posts_(w.posts) {}

    [[nodiscard]] proto::MailboxAct serve(
        proto::MailboxSelectIndex select,
        const proto::user_io::PollFrame& frame,
        ActBytes bytes,
        BulkBytes bulk
    ) noexcept override;
    [[nodiscard]] proto::MailboxAct settle(
        const proto::MailboxResult& result,
        ActBytes bytes,
        BulkBytes bulk
    ) noexcept override;
    void begin_core() noexcept override;
    void rebind(std::string_view stem, bool present) noexcept override;

    void refill_one() noexcept override { TASTY_SEAT_BODY(MsxSaveServant); }

    [[nodiscard]] bool rest() const noexcept override {
        TASTY_SEAT_BODY(MsxSaveServant);
        return true;
    }

    void release() noexcept override { TASTY_SEAT_BODY(MsxSaveServant); }

private:
    const os::IClock& clock_;
    ServantPosts posts_;
    std::optional<SaveOwnersGen> gen_{};
};

}
