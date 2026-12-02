// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "os/connect/bluez_agent.h"
#include "os/connect/dbus_connection.h"
#include "os/connect/dbus_header.h"
#include "os/connect/dbus_incoming.h"
#include "os/connect/passkey.h"
#include "os/connect/pin_code.h"
#include "svc/connect/prompt_gen.h"

namespace mister::svc::connect {

class BtAgent {
public:
    struct Reply {
        PromptGen gen{};
        os::connect::DbusHeader header{};
        enum class Act : std::uint8_t {
            None,
            Accept,
            Reject,
            Cancel,
            Pin,
            Passkey,
        };
        Act act = Act::None;
        os::connect::PinCode pin{};
        os::connect::Passkey passkey = os::connect::Passkey::zero();
    };

    static constexpr std::size_t kReplyArena = 64;
    static constexpr std::string_view kDefaultPin{"0000"};

    [[nodiscard]] static os::connect::PinCode default_pin() noexcept {
        const auto pin = os::connect::PinCode::parse(kDefaultPin);
        return pin ? *pin : os::connect::PinCode{};
    }

    static void send(os::connect::DbusConnection& bus, const Reply& reply) noexcept {
        const os::connect::DbusIncoming call{reply.header, {}};
        switch (reply.act) {
            case Reply::Act::None:
                return;
            case Reply::Act::Accept: {
                auto header = os::connect::BluezAgent::accepted_reply(call);
                if (header)
                    (void)os::connect::BluezAgent::send(bus, call, *header, {});
                return;
            }
            case Reply::Act::Reject: {
                auto header = os::connect::BluezAgent::rejected_reply(call);
                if (header)
                    (void)os::connect::BluezAgent::send(bus, call, *header, {});
                return;
            }
            case Reply::Act::Cancel: {
                auto header = os::connect::BluezAgent::canceled_reply(call);
                if (header)
                    (void)os::connect::BluezAgent::send(bus, call, *header, {});
                return;
            }
            case Reply::Act::Pin: {
                auto header = os::connect::BluezAgent::pin_reply(call);
                if (!header)
                    return;
                std::array<std::byte, kReplyArena> arena{};
                const std::string_view text = reply.pin.size() == 0 ? kDefaultPin
                                                                    : reply.pin.view();
                auto body = os::connect::BluezAgent::encode_pin(text, arena);
                if (!body)
                    return;
                (void)os::connect::BluezAgent::send(bus, call, *header, *body);
                return;
            }
            case Reply::Act::Passkey: {
                auto header = os::connect::BluezAgent::passkey_reply(call);
                if (!header)
                    return;
                std::array<std::byte, kReplyArena> arena{};
                auto body = os::connect::BluezAgent::encode_passkey(reply.passkey, arena);
                if (!body)
                    return;
                (void)os::connect::BluezAgent::send(bus, call, *header, *body);
                return;
            }
        }
    }
};

}
