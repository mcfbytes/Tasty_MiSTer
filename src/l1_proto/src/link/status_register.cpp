// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/prelude.h"
#include "proto/link/wire.h"
#include "proto/link/status_register.h"
#include "proto/uio_opcodes.h"

namespace mister::proto::link {

void StatusRegister::adopt(const StatusWord& word) noexcept {
    shadow_ = word;
    dirty_ = true;
}

void StatusRegister::write(const StatusEdit& edit) noexcept {
    const StatusWord next = edit.over(value());
    for (unsigned i = 0; i < kWords; ++i) {
        if (next.words[i] != shadow_.words[i]) {
            shadow_.words[i] = next.words[i];
            dirty_ = true;
        }
    }
}

StatusWord StatusRegister::value() const noexcept {
    return shadow_;
}

Ex<void> StatusRegister::flush(Wire& wire, ILinkFrame& frame) {
    const StatusWord next = value();
    wire.before_status(sent_, next);
    if (auto r = frame.begin(UioOp::SetStatus2); !r)
        return r;
    for (unsigned i = 0; i < kWords; ++i) {
        if (auto r = frame.word(shadow_.words[i]); !r)
            return r;
    }
    if (auto r = frame.end(); !r)
        return r;
    dirty_ = false;
    sent_ = next;
    return {};
}

}
