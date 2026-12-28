// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/msx/msx_save_servant.h"

#include <optional>
#include <string_view>

#include "cores/msx/msx_save_frame.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/uio_opcodes.h"

namespace mister::cores::msx {

namespace {

[[nodiscard]] proto::MailboxAct read_owners(proto::MailboxAct::NotBefore at) noexcept {
    return infra::make<proto::MailboxAct>(proto::MailboxAct::BusRead{
        .not_before = at,
        .opcode = proto::UioOp::NvramInfo,
        .len = kOwnersLen
    });
}

}

proto::MailboxAct MsxSaveServant::serve(
    proto::MailboxSelectIndex,
    const proto::user_io::PollFrame& frame,
    ActBytes,
    BulkBytes
) noexcept {
    TASTY_SEAT_BODY(MsxSaveServant);
    const std::optional<SaveOwnersGen> gen = head_of(frame);
    if (!gen)
        return {};
    gen_ = gen;
    return read_owners({});
}

proto::MailboxAct MsxSaveServant::settle(
    const proto::MailboxResult& result,
    ActBytes,
    BulkBytes bulk
) noexcept {
    TASTY_SEAT_BODY(MsxSaveServant);
    if (!gen_)
        return {};
    if (result.end != proto::MailboxResult::End::Done)
        return read_owners(clock_.now() + kReadAgain);
    if (posts_.save_owners)
        posts_.save_owners->publish(owners_of(*gen_, bulk.first<kOwnersBytes>()));
    if (posts_.main_wake)
        posts_.main_wake->kick_if_armed();
    return {};
}

void MsxSaveServant::begin_core() noexcept {
    TASTY_SEAT_BODY(MsxSaveServant);
    gen_.reset();
}

void MsxSaveServant::rebind(std::string_view, bool) noexcept {
    TASTY_SEAT_BODY(MsxSaveServant);
}

}
