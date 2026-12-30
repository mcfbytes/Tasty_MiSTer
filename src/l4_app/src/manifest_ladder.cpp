// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/manifest_ladder.h"

#include <utility>
#include <variant>

#include "app/file_intern.h"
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
    h.owner.io().windows.refused(why);
    pc_ = Pc::Next;
}

ManifestLadder::Pass ManifestLadder::rung_(Host& h) {
    LoadLadder::Host rung = LoadLadder::Host::over(h.owner, h.level);
    const LoadLadder::Pass pass = load_->step(rung);
    if (pass != LoadLadder::Pass::Done && pass != LoadLadder::Pass::Failed) {
        return pass;
    }
    load_.reset();
    if (pass == LoadLadder::Pass::Done) {
        h.owner.io().windows.opened();
    } else {

        h.owner.io().windows.refused(Errc::io);
        acts_->mark_torn();
    }
    pc_ = Pc::Next;
    return Pass::Stepped;
}

ManifestLadder::Pass ManifestLadder::send_(Host& h) {
    LinkTxChannel<SeatTag::Main>& inbox = h.owner.io().inbox;
    if (inbox.ring().size() >= proto::kLinkTxCapacity)
        return Pass::Waiting;
    cores::SendBracket& b = *bracket_;

    const std::uint64_t bytes = b.bytes.empty() ? b.aux : b.bytes.size();
    const auto refused = [this](Errc why) {
        return why == Errc::would_block ? Pass::Waiting : fail_(why);
    };
    proto::FileId payload{};
    if (b.bytes.empty()) {

        const auto id = inbox.intern_file_path(rel_.view(), proto::FileSize{}, svc::Crc32{}, b.aux);
        if (!id)
            return refused(id.error().code);
        payload = *id;
    } else {
        auto id = inbox.offer_file(FileIntern{.bytes = std::move(b.bytes), .path = rel_.view()});
        if (!id) {

            b.bytes = std::move(id.error().file.bytes);
            return refused(id.error().why.code);
        }
        payload = *id;
    }
    const proto::ActKey16 act = echo_wait_.mint(h.owner);
    proto::LinkOp::StagePayload op{.payload = payload, .dest = b.index, .act = act};
    kStockFileTxChunk.stamp(op);
    if (!h.owner.io().inbox.push(op))
        return fail_(Errc::would_block);
    bracket_.reset();
    echo_wait_.arm(act, h.now, proto::FileSize{bytes}, kEcho);
    pc_ = Pc::Echo;
    return Pass::Stepped;
}

ManifestLadder::Pass ManifestLadder::echo_(Host& h) {
    switch (echo_wait_.poll(h.level, h.now)) {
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
    pc_ = Pc::Over;
    return Pass::Failed;
}

Rung::Pass ManifestLadder::step(const RungEdges& edges, IRungHost& owner) {
    TASTY_SEAT_BODY(ManifestLadder);
    Host h{
        .owner = owner,
        .level = edges.level,
        .map = edges.window_map,
        .aperture = edges.aperture,
        .now = edges.clock.now()
    };
    return step(h);
}

}
