// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/companion_walk.h"

#include "infra/prelude.h"
#include "proto/link_op.h"

namespace mister::app {

Ex<CompanionWalk> CompanionWalk::start(
    const cores::CompanionPlan& plan,
    proto::CompanionBindGen gen,
    std::unique_ptr<cores::ILoader> loader,
    std::span<const cores::CoreWindowDecl> windows,
    infra::OptRef<pcm::CompanionHost::Binds> binds
) {
    if (gen.is_none() || (plan.load && loader == nullptr))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    CompanionWalk w(plan, gen, std::move(loader), windows, binds);
    if (!w.stem_.assign(plan.stem) || (plan.load && !w.source_.assign(plan.load->row.source)))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 1});
    w.plan_.stem = {};
    if (w.plan_.load)
        w.plan_.load->row.source = {};
    return w;
}

bool CompanionWalk::wants_pass(
    const LinkTxChannel<SeatTag::Main>& inbox,
    const FileTxLevelCell& level
) const noexcept {
    TASTY_SEAT_BODY(CompanionWalk);
    switch (pc_) {
        case Pc::Over:
            return false;
        case Pc::Load:
            return !walk_ || walk_->wants_pass(inbox, level);
        case Pc::Bind:
        case Pc::Before:
        case Pc::After:
            return inbox.ring().size() < proto::kLinkTxCapacity;
    }

    return false;
}

CompanionWalk::Pass CompanionWalk::step(Host& h) {
    TASTY_SEAT_BODY(CompanionWalk);
    switch (pc_) {
        case Pc::Bind:
            return bind_(h);
        case Pc::Before:
            return write_(h, plan_.load->before, proto::MailboxPoll::Off, Pc::Load);
        case Pc::Load:
            return load_(h);
        case Pc::After:
            return write_(h, plan_.after, plan_.poll, Pc::Over);
        case Pc::Over:
            break;
    }
    return Pass::Done;
}

CompanionWalk::Pass CompanionWalk::bind_(Host& h) {
    if (h.binds) {
        const pcm::CompanionBind m = infra::make<pcm::CompanionBind>(
            pcm::CompanionBind::Bind{.stem = stem_, .gen = gen_, .present = plan_.present}
        );
        if (!h.binds->push(m))
            return Pass::Waiting;
        bound_ = true;
    }
    pc_ = plan_.load ? Pc::Before : Pc::After;
    return Pass::Stepped;
}

CompanionWalk::Pass CompanionWalk::write_(
    Host& h,
    const proto::MailboxWords& words,
    proto::MailboxPoll poll,
    Pc next
) {
    const proto::LinkOp::MailboxWrite
        op{.opcode = plan_.opcode, .poll = poll, .gen = gen_, .words = words};
    if (!h.load.rung.inbox.push(op))
        return Pass::Waiting;
    pc_ = next;
    return next == Pc::Over ? Pass::Done : Pass::Stepped;
}

CompanionWalk::Pass CompanionWalk::load_(Host& h) {
    if (!walk_) {
        cores::LoadPlan p{};
        p.rows[0] = plan_.load->row;
        p.rows[0].source = source_.view();
        p.count = 1;

        auto w = LoadWalk::start(std::move(loader_), p, windows_, ContentEdge::Companion);
        if (!w) {
            pc_ = Pc::After;
            return Pass::Stepped;
        }
        walk_.emplace(std::move(*w));
    }
    const LoadWalk::Pass pass = walk_->step(h.load);
    if (pass == LoadWalk::Pass::Stepped)
        return Pass::Stepped;
    if (pass == LoadWalk::Pass::Waiting)
        return Pass::Waiting;
    loaded_ = pass == LoadWalk::Pass::Done;
    walk_.reset();
    pc_ = Pc::After;
    return Pass::Stepped;
}

Rung::Pass CompanionWalk::step(const RungEdges& edges, cores::ILadderHost& owner) {
    TASTY_SEAT_BODY(CompanionWalk);
    const LoadLadder::Host rung{edges.inbox, edges.level, edges.events, edges.lane};
    Host h{
        .load =
            LoadWalk::Host{
                .rung = rung,
                .owner = owner,
                .map = edges.window_map,
                .aperture = edges.aperture,
                .vfs = edges.vfs,
                .now = edges.clock.now()
            },
        .binds = binds_
    };
    switch (step(h)) {
        case Pass::Stepped:
            return Rung::Pass::Stepped;
        case Pass::Waiting:
            return Rung::Pass::Waiting;
        case Pass::Done:
            return Rung::Pass::Done;
    }
    return Rung::Pass::Failed;
}

}
