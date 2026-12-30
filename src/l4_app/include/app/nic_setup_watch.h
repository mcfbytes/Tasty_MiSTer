// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/event.h"
#include "cores/nic_choice.h"
#include "cores/nic_setup.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "svc/nic_card_setup.h"
#include "svc/nic_control.h"
#include "svc/nic_personality.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class NicSetupWatch {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Look {
        proto::BindGeneration gen{};
        svc::MakeNic make = nullptr;
        const cores::INicSetup& role;
        const proto::StatusWord& status;
        const svc::Vfs& vfs;
        std::string_view home;
    };

    void bind(
        infra::OptRef<svc::NicControlInbox> inbox,
        infra::OptRef<svc::NicCardSetupCell> setup
    ) noexcept {
        inbox_ = inbox;
        cell_ = setup;
    }

    [[nodiscard]] std::optional<InfoId> look(const Look& now);

private:
    struct Asked {
        proto::BindGeneration gen{};
        cores::NicChoice choice{};
        bool ready = false;
    };

    infra::OptRef<svc::NicControlInbox> inbox_{};
    infra::OptRef<svc::NicCardSetupCell> cell_{};
    std::optional<Asked> asked_{};
    svc::NicCardSetup setup_{};
};

}
