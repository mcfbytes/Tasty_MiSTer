// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "cores/minimig/a2065_command.h"
#include "cores/minimig/a2065_window.h"
#include "cores/minimig/lance_registers.h"
#include "infra/seat.h"

namespace mister::cores::minimig {

class A2065Line {
    TASTY_SEAT_RESIDENT(Nic);

public:
    enum class Post : std::uint8_t { Each, Held };

    A2065Line(A2065Window window, A2065CommandSeq consumed, Post post) noexcept
        : window_(window),
          consumed_(consumed),
          post_(post) {}

    void raised(const LanceRegisters& regs) noexcept {
        if (post_ == Post::Each)
            push(regs);
    }

    void push(const LanceRegisters& regs) noexcept {
        window_.store_shadow(regs.shadow());
        window_.store_interrupt({.raised = regs.interrupt_line(), .consumed = consumed_});
    }

private:
    A2065Window window_;
    A2065CommandSeq consumed_;
    Post post_;
};

}
