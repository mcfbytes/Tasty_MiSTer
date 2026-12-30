// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "app/board_ops.h"
#include "app/mra_facts.h"
#include "app/owner_io.h"
#include "app/session_bindings.h"
#include "app/uart_binding.h"
#include "app/ui_request.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/conf_str.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

[[nodiscard]] std::array<std::string_view, SessionBindings::kIdentityFields> bind_identity_fields(
    const proto::ConfStr& conf
) noexcept;

class BindTail {
    TASTY_SEAT_RESIDENT(Main);

public:
    BindTail(const svc::Vfs& vfs, infra::OptRef<ISleeper> sleeper) noexcept
        : vfs_(vfs),
          sleeper_(sleeper) {}

    [[nodiscard]] bool identity(const proto::ConfStr& conf, OwnerIo& io);
    void joy(const proto::ConfStr& conf, OwnerIo& io) noexcept;
    void facts(const MraFacts& facts, OwnerIo& io) noexcept;

    struct UartCaps {
        bool capable = false;
        UartBinding::Tokens tokens{};
        [[nodiscard]] static UartCaps of(const proto::ConfStr* conf) noexcept;
    };

    [[nodiscard]] static bool usb_serial_present() noexcept;

    UartBinding uart(std::string_view core_name, const proto::ConfStr* conf, OwnerIo& io);

    [[nodiscard]] bool rebind_uart(
        const UartBinding& binding,
        UiRequest::UartApply apply,
        OwnerIo& io
    );

    [[nodiscard]] bool release_start_hold(OwnerIo& io);

    [[nodiscard]] bool front_end_pal(bool pal, OwnerIo& io);

private:
    const svc::Vfs& vfs_;
    infra::OptRef<ISleeper> sleeper_;
};

}
