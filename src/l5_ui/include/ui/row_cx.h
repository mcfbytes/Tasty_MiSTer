// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/page_call.h"

namespace mister::ui {

class IOptionHost;
class ISettingHost;

struct RowView {
    PageView at;
    infra::OptRef<const IOptionHost> host{};
    infra::OptRef<const ISettingHost> settings{};
};

struct RowCx {
    TASTY_SEAT_RESIDENT(Ui);

    PageCall& at;
    infra::OptRef<IOptionHost> host{};
    infra::OptRef<ISettingHost> settings{};

    [[nodiscard]] RowView view() const {
        RowView out{.at = at.view()};
        if (host)
            out.host = infra::OptRef<const IOptionHost>{*host};
        if (settings)
            out.settings = infra::OptRef<const ISettingHost>{*settings};
        return out;
    }
};

}
