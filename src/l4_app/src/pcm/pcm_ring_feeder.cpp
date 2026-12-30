// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pcm/pcm_ring_feeder.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>

#include "infra/prelude.h"

namespace mister::app::pcm {

void PcmRingFeeder::wake_main_() noexcept {
    wires_.wakes.add();
    commands_.kick_if_armed();
}

void PcmRingFeeder::request_park() noexcept {

    const PcmLatch::Ticket before = park_.newest();
    if (park_.ask(PcmRelease::Media).gen != before.gen)
        wires_.wakes.add();
}

void PcmRingFeeder::request_swap_() noexcept {
    const PcmLatch::Ticket before = park_.newest();
    if (park_.ask(PcmRelease::Source).gen != before.gen)
        wires_.wakes.add();
}

bool PcmRingFeeder::ready_for_source() noexcept {
    TASTY_SEAT_BODY(PcmRingFeeder);
    if (source_live_()) {
        request_swap_();
        return false;
    }

    return !park_.outstanding() && reap_media_();
}

Ex<void> PcmRingFeeder::adopt_ring(hal::FpgaMemory&& ring) noexcept {
    TASTY_SEAT_BODY(PcmRingFeeder);

    const std::size_t len = ring.region().len;

    if (len == 0 || (len & (len - 1)) != 0 || len > std::numeric_limits<std::uint32_t>::max()) {
        return std::unexpected(
            Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(len)}
        );
    }

    if (source_live_() || !reap_media_()) {
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }

    PcmMedia m{};
    m.ring.emplace(std::move(ring));
    m.stamp = wires_.latch.asked();
    if (auto r = hand_over_<PcmCommand::AttachRing>(m); !r) {
        ring = std::move(*m.ring);
        return r;
    }

    park_.handed_over();
    rings_handed_ = rings_handed_.next();

    return {};
}

void PcmRingFeeder::adopt_source_row(cores::PcmSourceRow source) noexcept {
    TASTY_SEAT_BODY(PcmRingFeeder);
    source_row_ = source;
}

Ex<void> PcmRingFeeder::set_sheet(std::string_view sheet) {
    TASTY_SEAT_BODY(PcmRingFeeder);

    if (source_live_()) {
        request_swap_();
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }

    if (park_.outstanding()) {
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }

    if (sheet.empty()) {
        PcmMedia none{};
        return hand_over_<PcmCommand::AttachSource>(none);
    }
    if (!attached()) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    PcmMedia m{};
    if (!m.sheet.assign(sheet))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    m.source = source_row_;
    if (auto r = hand_over_<PcmCommand::AttachSource>(m); !r)
        return r;

    sources_handed_ = sources_handed_.next();

    wires_.wakes.add();
    commands_.kick();
    return {};
}

void PcmRingFeeder::detach() noexcept {

    request_park();
}

bool PcmRingFeeder::reap_media_() noexcept {
    while (PcmFeedWires::Media::Loan back = media_.reap()) {
    }
    return media_.has_free();
}

template <class Alt>
Ex<void> PcmRingFeeder::hand_over_(PcmMedia& media) noexcept {
    (void)reap_media_();
    PcmFeedWires::Media::Loan loan = media_.acquire();
    if (!loan)
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});

    if (commands_.size() >= kPcmCommandDepth) {
        wires_.drops.add();
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    const xthread::PoolSlot slot = loan.slot();
    *loan = std::move(media);
    media_.send(std::move(loan));

    if (!commands_.push(infra::make<PcmCommand>(Alt{slot}))) {
        wires_.refused_markers.add();
        return std::unexpected(slot.refusal(Errc::busy, ERR_SITE()));
    }
    return {};
}

Ex<void> PcmRingFeeder::submit_(const PcmCommand& c) noexcept {

    if (park_.outstanding() || !source_live_()) {
        wires_.discards.add();
        return {};
    }
    if (!commands_.push(c)) {
        wires_.drops.add();
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    wires_.wakes.add();
    return {};
}

Ex<void> PcmRingFeeder::play(svc::TrackNumber track, bool loop) {
    TASTY_SEAT_BODY(PcmRingFeeder);
    return submit_(infra::make<PcmCommand>(PcmCommand::Play{track, loop}));
}

Ex<void> PcmRingFeeder::stop() {
    TASTY_SEAT_BODY(PcmRingFeeder);
    return submit_(infra::make<PcmCommand>(PcmCommand::Stop{}));
}

Ex<void> PcmRingFeeder::resume() {
    TASTY_SEAT_BODY(PcmRingFeeder);
    return submit_(infra::make<PcmCommand>(PcmCommand::Resume{}));
}

void PcmRingFeeder::observe_read_point(cores::PcmRingPoint at) noexcept {
    TASTY_SEAT_BODY(PcmRingFeeder);

    if (ever_observed_ && at == last_observed_)
        return;
    last_observed_ = at;
    ever_observed_ = true;
    wires_.read_point.publish(at);
    wake_main_();
}

cores::PcmFeedState PcmRingFeeder::state() const noexcept {
    TASTY_SEAT_BODY(PcmRingFeeder);
    return wires_.state.sample().value;
}

bool PcmRingFeeder::can_serve() noexcept {
    TASTY_SEAT_BODY(PcmRingFeeder);

    return source_live_() && attached();
}

PcmRingFeeder::Ended PcmRingFeeder::sample_ended_() noexcept {
    const auto s = wires_.state.sample();
    if (s) {
        ended_.rings = s.value.rings_ended;
        ended_.sources = s.value.sources_ended;
    }
    return ended_;
}

bool PcmRingFeeder::source_live_() noexcept {
    return sources_handed_ != sample_ended_().sources;
}

}
