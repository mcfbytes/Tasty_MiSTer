// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "cores/mailbox_req_id.h"
#include "cores/mailbox_types.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/run.h"

namespace mister::cores {

using SharePageRun = infra::affine::Run<infra::ByteOffset>;

class ISharePage {
public:
    virtual ~ISharePage() = default;

    [[nodiscard]] virtual infra::ByteCount size() const noexcept = 0;

    [[nodiscard]] virtual MailboxWord request_word() const noexcept = 0;

    virtual void read(infra::ByteOffset at, std::span<std::byte> into) const noexcept = 0;
    virtual void write(infra::ByteOffset at, std::span<const std::byte> from) noexcept = 0;

    virtual void acknowledge(MailboxReqId id) noexcept = 0;

protected:
    ISharePage() = default;
    ISharePage(const ISharePage&) = default;
    ISharePage& operator=(const ISharePage&) = default;
};

}
