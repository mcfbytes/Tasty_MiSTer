// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/lw_stage_endpoint.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <span>
#include <utility>
#include <vector>

#include "proto/stage_done.h"
#include "proto/stage_table.h"

namespace mister::app {

void LwStageEndpoint::publish_hook_(const StageRoute& r) noexcept {
    w_.route.publish(r);
}

void LwStageEndpoint::prepare_hook_(const StageGrant& g) noexcept {

    if (!w_.doorbell)
        doorbell_.emplace(hal::reg::Block::redeem(g.block));
    if (!w_.done)
        done_.emplace(hal::reg::Block::redeem(g.body.done));
}

bool LwStageEndpoint::arm_hook_(const StageGrant& g) noexcept {
    const std::optional<os::PhysAddr> at = g.body.extent.base.physical_in(w_.aperture);
    if (!at) {
        std::fprintf(
            stderr,
            "mister: the STAGE extent is not bound: it lies outside this board's "
            "FPGA DDR aperture, so ROM images stay on the link\n"
        );
        return false;
    }
    auto win = LoadWindow<seat_owner::Main>::open(
        w_.map,
        w_.aperture,
        *at,
        g.body.extent.size.file_word<std::uint64_t>()
    );
    if (!win) {
        std::fprintf(
            stderr,
            "mister: the STAGE extent is not bound: its DDR window is refused (%s, detail "
            "0x%08x), so ROM images stay on the link\n",
            infra::errc_name(win.error().code).value_or("?").data(),
            win.error().detail
        );
        return false;
    }
    window_.emplace(std::move(*win));
    std::fprintf(stderr, "mister: the STAGE extent is bound: the boot ladder stages ROM images\n");
    return true;
}

void LwStageEndpoint::answer_hook_(proto::BuildGeneration gen) noexcept {
    tally_.bind_gen = gen;
    publish_();
}

void LwStageEndpoint::unbind_hook_() noexcept {
    posted_ = proto::StageSeq{};
    window_.reset();
    doorbell_.reset();
    done_.reset();
}

LwStageEndpoint::Port& LwStageEndpoint::doorbell_port_() noexcept {
    return w_.doorbell ? *w_.doorbell : static_cast<Port&>(*doorbell_);
}

LwStageEndpoint::Port& LwStageEndpoint::done_port_() noexcept {
    return w_.done ? *w_.done : static_cast<Port&>(*done_);
}

Error LwStageEndpoint::fail_(Error why) noexcept {
    posted_ = proto::StageSeq{};
    tally_.failures.add();
    publish_();
    return why;
}

Ex<void> LwStageEndpoint::post(const cores::StagedRun& run, os::RawMonotonicClock::time_point now) {
    TASTY_SEAT_BODY(LwStageEndpoint);
    if (!bound() || !window_)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    if (posted_.posted())
        return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
    const os::FileSize extent = os::FileSize::of(infra::ByteCount{window_->size()});
    const auto layout = proto::StageTable::plan(run.writes(), extent);
    if (!layout)
        return std::unexpected(fail_(layout.error()));
    if (!lease_())
        return std::unexpected(Error{Errc::stale, ERR_SITE(), 0});
    const proto::StageSeq seq = seq_.next();
    const std::vector<proto::StageEntry> entries = proto::StageTable::entries(run.writes());
    const std::vector<std::byte> table = proto::StageTable::encode_entries(entries);
    const auto header = proto::StageTable::encode_header(seq, entries);

    struct Piece {
        os::FileSize at{};
        std::span<const std::byte> bytes{};
    };

    const std::array pieces{
        Piece{.at = layout->table, .bytes = run.bytes()},
        Piece{.at = os::FileSize::of(proto::StageTable::kHeaderBytes), .bytes = table},
        Piece{.at = {}, .bytes = header}
    };
    bool ok = std::ranges::all_of(pieces, [&](const Piece& p) {
        auto n = window_->write(p.at.file_word<std::size_t>(), p.bytes);
        return n && *n == p.bytes.size();
    });
    if (ok) {
        window_->publish();
        window_->handoff();
        proto::StageTable::Header back{};
        auto n = window_->read(0, back);
        ok = n && *n == back.size() && back == header;
    }
    if (!ok) {
        release_();
        return std::unexpected(fail_(Error{Errc::io, ERR_SITE(), 0}));
    }
    seq_ = seq;
    doorbell_port_().write(hal::WordCell::Reg::Value, seq.doorbell());
    release_();
    posted_ = seq;
    due_ = os::Deadline::at_point(now + echo_bound(run.size(), kCopy));
    tally_.posts.add();
    publish_();
    std::fprintf(
        stderr,
        "mister: the STAGE run is posted: staged %zu bytes in %zu entries\n",
        run.bytes().size(),
        entries.size()
    );
    return {};
}

Ex<bool> LwStageEndpoint::poll(os::RawMonotonicClock::time_point now) {
    TASTY_SEAT_BODY(LwStageEndpoint);
    if (!posted_.posted())
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    if (!bound())
        return std::unexpected(fail_(Error{Errc::stale, ERR_SITE(), 0}));
    if (!lease_())
        return std::unexpected(Error{Errc::stale, ERR_SITE(), 0});
    const proto::StageDone done = proto::StageDone::of(
        done_port_().read(hal::WordCell::Reg::Value)
    );
    release_();
    switch (done.answers(posted_)) {
        case proto::StageStatus::Busy:
            tally_.busy_polls.add();
            if (due_.expired_at(now))
                return std::unexpected(fail_(posted_.refusal(Errc::timeout, ERR_SITE())));
            return false;
        case proto::StageStatus::Done:
            posted_ = proto::StageSeq{};
            tally_.copies.add();
            publish_();
            return true;
        case proto::StageStatus::BadTable:
            return std::unexpected(fail_(posted_.refusal(Errc::bad_format, ERR_SITE())));
        case proto::StageStatus::BadRange:
            return std::unexpected(fail_(posted_.refusal(Errc::slot_range, ERR_SITE())));
        case proto::StageStatus::Refused:
            return std::unexpected(fail_(posted_.refusal(Errc::negotiation, ERR_SITE())));
    }
    return std::unexpected(fail_(Error{Errc::contract, ERR_SITE(), 0}));
}

}
