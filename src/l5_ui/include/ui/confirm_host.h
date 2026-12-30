// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "ui/page.h"
#include "ui/popup_answer.h"

namespace mister::ui {

class IConfirmHost {
public:
    virtual ~IConfirmHost() = default;

    virtual Transition on_confirm(RowIndex choice, PageCall& at) = 0;

    virtual Transition on_cancel(PageCall&) { return Transition::pop(); }

protected:
    IConfirmHost() = default;
    IConfirmHost(const IConfirmHost&) = default;
    IConfirmHost& operator=(const IConfirmHost&) = default;
};

[[nodiscard]] inline Transition deliver(
    const ConfirmAnswer& answer,
    IConfirmHost& host,
    PageCall& at
) {
    return answer.choice ? host.on_confirm(*answer.choice, at) : host.on_cancel(at);
}

}
