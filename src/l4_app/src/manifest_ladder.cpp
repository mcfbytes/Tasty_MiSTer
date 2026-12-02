// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/manifest_ladder.h"

#include <utility>
#include <variant>

#include "cores/addressed_load.h"
#include "cores/manifest_act.h"
#include "infra/prelude.h"
#include "proto/link_op.h"

namespace mister::app {

ManifestLadder::Pass ManifestLadder::step(Host& h) {
    TASTY_SEAT_BODY(ManifestLadder);
    switch (pc_) {
        case Pc::Next:
            return next_(h);
        case Pc::Window:
            return rung_(h);
        case Pc::Send:
            return send_(h);
        case Pc::Echo:
            return echo_(h);
        case Pc::Over:
            break;
    }
    return Pass::Failed;
}

bool ManifestLadder::wants_pass(
    const LinkTxChannel<SeatTag::Main>& inbox,
    const FileTxLevelCell& level
) const noexcept {
    TASTY_SEAT_BODY(ManifestLadder);
    switch (pc_) {
        case Pc::Next:
            return true;
        case Pc::Window:
            return load_ && load_->wants_pass(inbox, level);
        case Pc::Send:
            return inbox.ring().size() < proto::kLinkTxCapacity;
        case Pc::Echo:
            return echo_wait_.ready(level);
        case Pc::Over:
            break;
    }
    return false;
}

ManifestLadder::Pass ManifestLadder::next_(Host& h) {
    std::optional<cores::ManifestAct> act = acts_->next();
    if (!act) {
        if (const std::optional<Errc> why = acts_->refusal())
            return fail_(*why);
        pc_ = Pc::Over;
        return Pass::Done;
    }
    switch (cores::kind_of(*act)) {
        case cores::ActKind::StageWindow:
            return window_(h, std::get<cores::StageWindow>(*act));
        case cores::ActKind::SendBracket:
            bracket_.emplace(std::move(std::get<cores::SendBracket>(*act)));
            pc_ = Pc::Send;
            return Pass::Stepped;
        case cores::ActKind::kCount:
            break;
    }
    return fail_(Errc::io);
}

ManifestLadder::Pass ManifestLadder::window_(Host& h, const cores::StageWindow& w) {
    const auto planned = cores::AddressedLoad::window_row(
        w.address,
        proto::FileSize{w.bytes},
        w.index,
        h.aperture
    );
    if (!planned) {
        refuse_window_(h, Errc::slot_range);
        return Pass::Stepped;
    }
    const auto at = w.address.physical_in(h.aperture);
    if (!at) {
        refuse_window_(h, Errc::aperture_range);
        return Pass::Stepped;
    }
    auto win = LoadWindow<seat_owner::Main>::open(h.map, h.aperture, *at, w.bytes);
    if (!win) {
        refuse_window_(h, win.error().code);
        return Pass::Stepped;
    }
    cores::TransferRow r = *planned;
    r.bracket = cores::RowBracket::None;
    LoadLadder::Job job{
        .loader = std::make_unique<cores::AddressedLoad>(h.aperture),
        .file = acts_->take_image(),
        .total = w.bytes,
        .wire_index = w.index,
        .act = h.owner.next_act(),
        .row = r
    };
    auto l = LoadLadder::start(std::move(job), std::move(*win), rel_.view());
    if (!l) {
        refuse_window_(h, l.error().code);
        return Pass::Stepped;
    }
    load_.emplace(std::move(*l));
    pc_ = Pc::Window;
    return Pass::Stepped;
}

void ManifestLadder::refuse_window_(Host& h, Errc why) noexcept {
    h.windows.refused(why);
    pc_ = Pc::Next;
}

ManifestLadder::Pass ManifestLadder::rung_(Host& h) {
    const LoadLadder::Pass pass = load_->step(h.rung);
    if (pass != LoadLadder::Pass::Done && pass != LoadLadder::Pass::Failed) {
        return pass == LoadLadder::Pass::Waiting ? Pass::Waiting : Pass::Stepped;
    }
    load_.reset();
    if (pass == LoadLadder::Pass::Done) {
        h.windows.opened();
    } else {

        h.windows.refused(Errc::io);
        acts_->mark_torn();
    }
    pc_ = Pc::Next;
    return Pass::Stepped;
}

ManifestLadder::Pass ManifestLadder::send_(Host& h) {
    LinkTxChannel<SeatTag::Main>& inbox = h.rung.inbox;
    if (inbox.ring().size() >= proto::kLinkTxCapacity)
        return Pass::Waiting;
    cores::SendBracket& b = *bracket_;

    if (!b.bytes.empty())
        send_file_ = FileIntern{.bytes = std::move(b.bytes), .path = rel_.view()};

    const std::uint64_t bytes = send_file_ ? send_file_->bytes.size() : b.aux;

    auto id = send_file_
        ? inbox.intern_file(std::move(*send_file_))
        : inbox.intern_file_path(rel_.view(), proto::FileSize{}, svc::Crc32{}, b.aux);
    if (!id)
        return id.error().code == Errc::would_block ? Pass::Waiting : fail_(id.error().code);
    send_file_.reset();
    const proto::ActKey16 act = echo_wait_.mint(h.owner);
    proto::LinkOp::StagePayload op{.payload = *id, .dest = b.index, .act = act};
    kStockFileTxChunk.stamp(op);
    if (!inbox.push(op))
        return fail_(Errc::would_block);
    bracket_.reset();
    echo_wait_.arm(act, h.now, proto::FileSize{bytes}, kEcho);
    pc_ = Pc::Echo;
    return Pass::Stepped;
}

ManifestLadder::Pass ManifestLadder::echo_(Host& h) {
    switch (echo_wait_.poll(h.rung.level, h.now)) {
        case EchoWait::Answer::Waiting:
            return Pass::Waiting;
        case EchoWait::Answer::Answered:
            break;
        case EchoWait::Answer::Dropped:
            return fail_(Errc::io);
        case EchoWait::Answer::TimedOut:
            return fail_(Errc::timeout);
    }
    pc_ = Pc::Next;
    return Pass::Stepped;
}

ManifestLadder::Pass ManifestLadder::fail_(Errc why) noexcept {
    failure_ = why;
    load_.reset();
    bracket_.reset();
    send_file_.reset();
    pc_ = Pc::Over;
    return Pass::Failed;
}

Rung::Pass ManifestLadder::step(const RungEdges& edges, cores::ILadderHost& owner) {
    TASTY_SEAT_BODY(ManifestLadder);
    Host h{
        .rung = LoadLadder::Host{edges.inbox, edges.level, edges.events, edges.lane},
        .owner = owner,
        .map = edges.window_map,
        .aperture = edges.aperture,
        .windows = edges.windows,
        .now = edges.clock.now()
    };
    switch (step(h)) {
        case Pass::Stepped:
            return Rung::Pass::Moved;
        case Pass::Waiting:
            return Rung::Pass::Waiting;
        case Pass::Done:
            return Rung::Pass::Done;
        case Pass::Failed:
            return Rung::Pass::Failed;
    }
    return Rung::Pass::Failed;
}

}
