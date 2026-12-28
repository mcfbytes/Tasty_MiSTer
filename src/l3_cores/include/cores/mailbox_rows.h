// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::proto::link {
class Wire;
}

namespace mister::cores {

class IMailboxRows {
public:
    virtual ~IMailboxRows() = default;

    virtual void service_mailbox_tick(proto::link::Wire& wire) noexcept = 0;

protected:
    IMailboxRows() = default;
    IMailboxRows(const IMailboxRows&) = default;
    IMailboxRows& operator=(const IMailboxRows&) = default;
};

}
