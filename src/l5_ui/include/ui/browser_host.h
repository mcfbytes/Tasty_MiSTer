// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>
#include <utility>

#include "ui/page.h"
#include "ui/popup_answer.h"

namespace mister::ui {

class IBrowserHost {
public:
    virtual ~IBrowserHost() = default;

    virtual Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) = 0;
    virtual Transition on_cancel(PageCall& at) = 0;

    virtual Transition on_eject(PageCall&) { return Transition{}; }

    virtual Transition on_clear(PageCall&) { return Transition{}; }

protected:
    IBrowserHost() = default;
    IBrowserHost(const IBrowserHost&) = default;
    IBrowserHost& operator=(const IBrowserHost&) = default;
};

[[nodiscard]] inline Transition deliver(
    const BrowseAnswer& answer,
    IBrowserHost& host,
    PageCall& at
) {
    switch (answer.verb) {
        case BrowseAnswer::Verb::Picked:
            return host.on_picked(answer.entry, answer.path, at);
        case BrowseAnswer::Verb::Cancel:
            return host.on_cancel(at);
        case BrowseAnswer::Verb::Eject:
            return host.on_eject(at);
        case BrowseAnswer::Verb::Clear:
            return host.on_clear(at);
    }
    std::unreachable();
}

}
