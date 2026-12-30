// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/cd_drives.h"

#include <algorithm>
#include <array>

#include "cores/minimig/cd_bus.h"
#include "cores/minimig/cd_decl.h"
#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/span_cut.h"

namespace mister::cores::minimig {

namespace {

bool is_none(const proto::DiskAct& act) noexcept {
    return act.kind() == proto::DiskAct::Kind::None;
}

}

void CdDrives::set_active(CdSlot slot, bool on) noexcept {
    TASTY_SEAT_BODY(CdDrives);
    switch (slot) {
        case CdSlot::Cd32:
            akiko_.set_active(on);
            return;
        case CdSlot::Cdtv:
            cdtv_.set_active(on);
            return;
    }
}

void CdDrives::bind(CdSlot slot, std::optional<CdDisc> disc, std::string_view path) noexcept {
    TASTY_SEAT_BODY(CdDrives);
    switch (slot) {
        case CdSlot::Cd32:
            akiko_.bind(std::move(disc), path);
            return;
        case CdSlot::Cdtv:
            cdtv_.bind(std::move(disc), path, clock_ref_().now());
            return;
    }
}

void CdDrives::set_speed(proto::DriveSpeed speed) noexcept {
    TASTY_SEAT_BODY(CdDrives);
    akiko_.set_speed(speed);
    cdtv_.set_speed(speed);
}

void CdDrives::reset() noexcept {
    TASTY_SEAT_BODY(CdDrives);
    akiko_.init();
    cdtv_.init(clock_ref_().now());
}

void CdDrives::osd_opened() noexcept {
    TASTY_SEAT_BODY(CdDrives);
    akiko_.on_osd(true);
    akiko_.on_osd(false);
    cdtv_.osd_opened();
}

void CdDrives::leaving() noexcept {
    TASTY_SEAT_BODY(CdDrives);
    akiko_.leaving();
    cdtv_.leaving();
}

DriveTally CdDrives::tally() const noexcept {
    TASTY_SEAT_BODY(CdDrives);
    DriveTally all = akiko_.tally();
    cdtv_.add_saves_to(all);
    return all;
}

void CdDrives::begin_core() noexcept {
    TASTY_SEAT_BODY(CdDrives);
    akiko_.forget();
    cdtv_.forget(clock_ref_().now());
    akiko_.set_active(false);
    cdtv_.set_active(false);
    set_speed(proto::DriveSpeed::Original);
    out_ = Out::None;
    status_fresh_ = false;
}

void CdDrives::lost_() noexcept {
    out_ = Out::None;
    akiko_.lost();
    cdtv_.lost();
}

void CdDrives::route_(const proto::user_io::PollFrame& block) noexcept {
    using infra::affine::in_bounds;
    if (!in_bounds(block.kept, cd_decl::kStatusAt))
        return;
    const CdStatus status{block.reply(cd_decl::kStatusAt)};
    akiko_.on_status(status);
    cdtv_.on_status(status);
    status_fresh_ = true;
    if (status.akiko_request() && in_bounds(block.kept, cd_decl::kAkikoDrainLast)) {

        const proto::ReplyCount more = cd_decl::kDrainLengths.after(
            block.reply(cd_decl::kAkikoDrainAt)
        );
        const proto::ReplyCount len = proto::ReplyCount{1} + more;
        std::array<std::byte, cd_decl::kAkikoDrainReplies.size()> frame{};
        const infra::ByteCount held = block.low_bytes(cd_decl::kAkikoDrainAt, len, frame);
        akiko_.on_command(held.first_in(std::span<const std::byte>{frame}));
    }
    if (status.akiko_sector_request() && in_bounds(block.kept, cd_decl::kSectorCounterAt)) {
        akiko_.on_sector_counter(
            akiko::SectorCounter::of(block.replies[cd_decl::kSectorCounterAt])
        );
    }

    if (status.cdtv_request() && !status.akiko_request()) {
        for (proto::ReplyIndex at = cd_decl::kCdtvDrainAt; in_bounds(block.kept, at);
             at += proto::ReplyCount{1})
            cdtv_.on_byte(block.replies[at].low_lane());
    }
}

proto::DiskAct CdDrives::serve(const proto::user_io::PollFrame& block, BulkBytes bulk) noexcept {
    TASTY_SEAT_BODY(CdDrives);
    if (out_ != Out::None)
        lost_();
    route_(block);
    const proto::DiskAct act = ask_drives_(bulk);
    return is_none(act) ? tick_(clock_ref_().now()) : act;
}

proto::DiskAct CdDrives::settle(BulkBytes bulk) noexcept {
    TASTY_SEAT_BODY(CdDrives);
    switch (std::exchange(out_, Out::None)) {
        case Out::Akiko:
            akiko_.settled(bulk);
            status_fresh_ = false;
            if (const proto::DiskAct more = akiko_.owed(bulk); !is_none(more))
                return sent_(Out::Akiko, more);
            return proto::DiskAct::none();
        case Out::Cdtv:
            cdtv_.settled(bulk);
            status_fresh_ = false;
            return proto::DiskAct::none();
        case Out::Tick:

            return ask_drives_(bulk);
        case Out::None:
            return proto::DiskAct::none();
    }
    return proto::DiskAct::none();
}

proto::DiskAct CdDrives::sent_(Out from, proto::DiskAct act) noexcept {
    last_ = from;
    out_ = act.last() ? Out::None : from;
    if (act.last())
        status_fresh_ = false;
    return act;
}

proto::DiskAct CdDrives::ask_drives_(BulkBytes bulk) noexcept {
    if (out_ != Out::None || !status_fresh_)
        return {};
    const Instant now = clock_ref_().now();
    const bool cdtv_first = last_ == Out::Akiko;

    const std::array<Out, 2> order = cdtv_first ? std::array<Out, 2>{Out::Cdtv, Out::Akiko}
                                                : std::array<Out, 2>{Out::Akiko, Out::Cdtv};
    for (const Out turn : order) {
        proto::DiskAct act = turn == Out::Cdtv ? cdtv_.next(now, bulk) : akiko_.next(now, bulk);
        if (is_none(act))
            continue;
        return sent_(turn, act);
    }
    return {};
}

proto::DiskAct CdDrives::tick_(Instant now) noexcept {
    std::optional<Instant> at = akiko_.deadline(now);
    if (const std::optional<Instant> c = cdtv_.deadline(now))
        at = at ? std::min(*at, *c) : c;

    if (!at || *at <= now)
        return {};
    out_ = Out::Tick;
    return cd_bus::wait_until(std::clamp(*at, now + kTickFloor, now + kTickCap));
}

}
