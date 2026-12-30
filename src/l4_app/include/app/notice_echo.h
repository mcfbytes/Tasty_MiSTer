// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/event.h"

namespace mister::app {

class INoticeEcho {
public:
    virtual ~INoticeEcho() = default;
    virtual void notice_info(InfoId id) noexcept = 0;

protected:
    INoticeEcho() = default;
    INoticeEcho(const INoticeEcho&) = default;
    INoticeEcho& operator=(const INoticeEcho&) = default;
};

}
