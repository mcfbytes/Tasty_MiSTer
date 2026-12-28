// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "cores/load_progress.h"
#include "cores/progress_ticker.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/image_sink.h"
#include "proto/link/spi_image_sink.h"

namespace mister::app {

class ProgressImageSink final : public proto::IImageSink {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit ProgressImageSink(proto::link::SpiImageSink& inner) noexcept : inner_(inner) {}

    [[nodiscard]] Ex<void> begin(
        proto::link::Wire& wire,
        proto::WideIoIndex index,
        const proto::SessionParams& params
    ) override {
        TASTY_SEAT_BODY(ProgressImageSink);
        return inner_.begin(wire, index, params);
    }

    [[nodiscard]] Ex<void> write(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> data
    ) override {
        TASTY_SEAT_BODY(ProgressImageSink);
        auto r = inner_.write(wire, data);
        if (r)
            count(wire, data.size());
        return r;
    }

    [[nodiscard]] Ex<std::size_t> write_taken(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> data
    ) override {
        TASTY_SEAT_BODY(ProgressImageSink);
        auto r = inner_.write_taken(wire, data);
        if (r)
            count(wire, *r);
        return r;
    }

    [[nodiscard]] Ex<void> end(proto::link::Wire& wire) override {
        TASTY_SEAT_BODY(ProgressImageSink);
        return inner_.end(wire);
    }

    void arm(proto::link::Wire& wire, cores::ILoadProgress& sink, std::uint64_t total) noexcept {
        TASTY_SEAT_BODY(ProgressImageSink);
        sent_ = 0;
        armed_ = true;
        tick_.bind(infra::OptRef<cores::ILoadProgress>{sink});
        tick_.begin(wire, proto::FileSize{total});
    }

    void count(proto::link::Wire& wire, std::uint64_t n) noexcept {
        TASTY_SEAT_BODY(ProgressImageSink);
        if (!armed_)
            return;
        sent_ += n;
        tick_.advance(wire, proto::FileSize{sent_});
    }

    void disarm(proto::link::Wire& wire) noexcept {
        TASTY_SEAT_BODY(ProgressImageSink);
        if (!armed_)
            return;
        armed_ = false;
        tick_.finish(wire);
        tick_.bind({});
    }

    [[nodiscard]] bool armed() const noexcept { return armed_; }

private:
    proto::link::SpiImageSink& inner_;
    cores::ProgressTicker tick_{};
    std::uint64_t sent_ = 0;
    bool armed_ = false;
};

}
