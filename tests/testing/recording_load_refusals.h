// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdio>
#include <vector>

#include "hal/load_refusal.h"
#include "hal/load_refusal_sink.h"

namespace mister::testing {

class RecordingLoadRefusals final : public hal::ILoadRefusalSink {
public:
    void refused(hal::LoadRefusal why) noexcept override {
        said.push_back(why);
        std::fprintf(stderr, "refusal told: %u\n", static_cast<unsigned>(why));
    }

    std::vector<hal::LoadRefusal> said;
};

}
