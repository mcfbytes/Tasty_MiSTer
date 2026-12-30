// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/popup_answer.h"
#include "ui/text_entry_result.h"
#include "ui/transition.h"

namespace mister::ui {

struct PageCall;

class ITextEntryHost {
public:
    virtual ~ITextEntryHost() = default;

    virtual Transition on_entered(const TextEntryResult& result, PageCall& at) = 0;

    virtual Transition on_cancel(PageCall&) { return Transition::pop(); }

protected:
    ITextEntryHost() = default;
    ITextEntryHost(const ITextEntryHost&) = default;
    ITextEntryHost& operator=(const ITextEntryHost&) = default;
};

[[nodiscard]] inline Transition deliver(
    const TextAnswer& answer,
    ITextEntryHost& host,
    PageCall& at
) {
    return answer.entered ? host.on_entered(*answer.entered, at) : host.on_cancel(at);
}

}
