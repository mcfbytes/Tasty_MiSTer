// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

#include "app/prelude_composer.h"
#include "app/video_stager.h"
#include "hal/types.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/uio_opcodes.h"
#include "svc/video/video_service.h"

namespace mister::app {

class ComposerSink final : public svc::video::VideoService::IVideoWireSink {
    TASTY_SEAT_RESIDENT(Ui);

public:
    ComposerSink(PreludeComposer& composer, VideoStager& wire) noexcept
        : composer_(composer),
          wire_(wire) {}

    [[nodiscard]] Ex<void> publish(proto::UioOp op, std::span<const hal::LinkWord> words) override {
        TASTY_SEAT_BODY(ComposerSink);
        return composer_.publish(op, words, wire_);
    }

private:
    PreludeComposer& composer_;
    VideoStager& wire_;
};

}
