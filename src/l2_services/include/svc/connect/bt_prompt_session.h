// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "infra/message_sum.h"
#include "infra/seat.h"
#include "os/connect/bt_addr.h"
#include "os/connect/dbus_header.h"
#include "os/connect/passkey.h"
#include "os/connect/pin_code.h"
#include "os/raw_monotonic_clock.h"
#include "svc/connect/bt_agent.h"
#include "svc/connect/bt_prompt.h"
#include "svc/connect/prompt_answer.h"
#include "svc/connect/prompt_gen.h"

namespace mister::svc::connect {

struct PinSeed {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr PinSeed stepped(PinSeed stride) const noexcept {
        const std::uint32_t next = v * stride.v + 1;
        return PinSeed{next};
    }

    [[nodiscard]] constexpr os::connect::Passkey shown() const noexcept {
        const std::uint32_t low = v % (os::connect::Passkey::kMax + 1);
        return *os::connect::Passkey::of(low);
    }

    friend constexpr bool operator==(PinSeed, PinSeed) = default;
};

inline constexpr PinSeed kBtPinStride{7919};

class BtPromptSession {
    TASTY_SEAT_EXEMPT(component);

public:
    struct Held {
        BtPrompt value{};
        bool held = false;
        os::connect::DbusHeader caller{};
    };

    struct Answer {
        PromptGen gen{};
        PromptAnswer answer = PromptAnswer::Cancel;
        os::connect::Passkey passkey = os::connect::Passkey::zero();
        os::connect::PinCode pin{};
    };

    [[nodiscard]] std::optional<BtPrompt> view() const noexcept {
        if (!prompt_)
            return std::nullopt;
        return prompt_->value;
    }

    [[nodiscard]] PromptGen next_gen() noexcept {
        next_gen_ = next_gen_.next();
        return next_gen_;
    }

    [[nodiscard]] os::connect::PinCode fresh_pin() noexcept {
        pin_seed_ = pin_seed_.stepped(kBtPinStride);
        const auto pin = os::connect::PinCode::parse(pin_seed_.shown().format6().view());
        if (!pin)
            return BtAgent::default_pin();
        return *pin;
    }

    [[nodiscard]] std::optional<BtAgent::Reply> show(
        BtPrompt prompt,
        bool held,
        const os::connect::DbusHeader& caller
    ) noexcept {
        std::optional<BtAgent::Reply> canceled;
        if (prompt_ && prompt_->held) {
            BtAgent::Reply reply{};
            reply.header = prompt_->caller;
            reply.act = BtAgent::Reply::Act::Cancel;
            canceled = reply;
        }
        Held next{};
        next.value = prompt;
        next.held = held;
        if (held)
            next.caller = caller;
        prompt_ = next;
        prompt_at_.reset();
        return canceled;
    }

    [[nodiscard]] std::optional<BtAgent::Reply> drop() noexcept {
        std::optional<BtAgent::Reply> canceled;
        if (prompt_ && prompt_->held) {
            BtAgent::Reply reply{};
            reply.header = prompt_->caller;
            reply.act = BtAgent::Reply::Act::Cancel;
            canceled = reply;
        }
        prompt_.reset();
        prompt_at_.reset();
        return canceled;
    }

    void note_answer(const Answer& answer) noexcept { answer_ = answer; }

    [[nodiscard]] std::optional<BtAgent::Reply> take_answer_reply() noexcept {
        if (!answer_)
            return std::nullopt;
        const Answer answer = *answer_;
        answer_.reset();
        if (!prompt_)
            return std::nullopt;
        BtAgent::Reply reply = plan(prompt_->value, answer);
        if (!(reply.gen == answer.gen))
            return std::nullopt;
        reply.header = prompt_->caller;
        prompt_.reset();
        prompt_at_.reset();
        return reply;
    }

    void arm(os::RawMonotonicClock::time_point now) noexcept {
        if (prompt_ && !prompt_at_)
            prompt_at_ = now;
    }

    [[nodiscard]] bool expired(
        os::RawMonotonicClock::time_point now,
        std::chrono::seconds timeout
    ) const noexcept {
        return prompt_ && prompt_at_ && now - *prompt_at_ >= timeout;
    }

    void reset() noexcept {
        prompt_.reset();
        prompt_at_.reset();
        answer_.reset();
    }

private:
    struct PlanSink {
        using Result = BtAgent::Reply;

        PromptAnswer answer = PromptAnswer::Cancel;
        os::connect::PinCode pin{};
        os::connect::Passkey passkey = os::connect::Passkey::zero();

        [[nodiscard]] static BtAgent::Reply decision(PromptGen gen, PromptAnswer answer) noexcept {
            BtAgent::Reply reply{};
            reply.gen = gen;
            if (answer == PromptAnswer::Accept)
                reply.act = BtAgent::Reply::Act::Accept;
            else if (answer == PromptAnswer::Reject)
                reply.act = BtAgent::Reply::Act::Reject;
            else
                reply.act = BtAgent::Reply::Act::Cancel;
            return reply;
        }

        [[nodiscard]] BtAgent::Reply on(const BtPrompt::ShowPasskey& prompt) noexcept {
            BtAgent::Reply reply{};
            reply.gen = prompt.gen;
            return reply;
        }

        [[nodiscard]] BtAgent::Reply on(const BtPrompt::ShowPin& prompt) noexcept {
            BtAgent::Reply reply{};
            reply.gen = prompt.gen;
            return reply;
        }

        [[nodiscard]] BtAgent::Reply on(const BtPrompt::Confirm& prompt) noexcept {
            return decision(prompt.gen, answer);
        }

        [[nodiscard]] BtAgent::Reply on(const BtPrompt::Authorize& prompt) noexcept {
            return decision(prompt.gen, answer);
        }

        [[nodiscard]] BtAgent::Reply on(const BtPrompt::EnterPasskey& prompt) noexcept {
            BtAgent::Reply reply = decision(prompt.gen, answer);
            if (reply.act == BtAgent::Reply::Act::Accept) {
                reply.act = BtAgent::Reply::Act::Passkey;
                reply.passkey = passkey;
            }
            return reply;
        }

        [[nodiscard]] BtAgent::Reply on(const BtPrompt::EnterPin& prompt) noexcept {
            BtAgent::Reply reply = decision(prompt.gen, answer);
            if (reply.act == BtAgent::Reply::Act::Accept) {
                reply.act = BtAgent::Reply::Act::Pin;
                reply.pin = pin.size() == 0 ? BtAgent::default_pin() : pin;
            }
            return reply;
        }

        [[nodiscard]] BtAgent::Reply misrouted(const BtPrompt&) noexcept {
            return BtAgent::Reply{};
        }
    };

    [[nodiscard]] static BtAgent::Reply plan(
        const BtPrompt& prompt,
        const Answer& answer
    ) noexcept {
        PlanSink sink{answer.answer, answer.pin, answer.passkey};
        return infra::dispatch<infra::AllRouted>(prompt, sink);
    }

    std::optional<Held> prompt_{};
    std::optional<os::RawMonotonicClock::time_point> prompt_at_{};
    std::optional<Answer> answer_{};
    PromptGen next_gen_{};
    PinSeed pin_seed_{};
};

}
