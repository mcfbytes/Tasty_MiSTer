// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "cores/ide/ide_remount_ask.h"
#include "cores/ide/ide_types.h"
#include "cores/remount_asked.h"
#include "cores/x86/x86_slot.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"

namespace mister::cores::x86 {

class RemountDesk final : public ide::IRemountAsk {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit RemountDesk(infra::OptRef<RemountCell> cell) noexcept : cell_(cell) {}

    void serve(IdeUnit::Channel at) noexcept;
    void served() noexcept;

    void asked(
        ide::RemountTarget target,
        ide::IdeDriveSelect addressed,
        std::string_view name
    ) noexcept override;

private:
    void publish_(X86Slot slot, std::string_view name) noexcept;

    infra::OptRef<RemountCell> cell_;
    std::optional<IdeUnit::Channel> serving_{};
};

}
