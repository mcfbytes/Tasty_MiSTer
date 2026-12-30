// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/load_belt.h"

#include <type_traits>
#include <utility>

#include "app/event.h"
#include "infra/prelude.h"

namespace mister::app {

bool LoadBelt::offer(BeltOrders&& orders, OwnerIo& io) {
    TASTY_SEAT_BODY(LoadBelt);
    if (orders.addons_after)
        addons_after_.emplace(std::move(*orders.addons_after));
    if (orders.addons)
        addons_.emplace(std::move(*orders.addons));
    const bool steps = orders.pieces || orders.load || orders.walk;
    if (steps && any_live(kLoaderBusy)) {
        io.tally.belt_offers_refused.add();
        io.tally.files_failed.add();
        return false;
    }
    if (orders.pieces)
        pieces_.emplace(std::move(*orders.pieces));
    if (orders.load)
        load_.emplace(std::move(*orders.load));
    if (orders.walk)
        walk_.emplace(std::move(*orders.walk));
    return true;
}

void LoadBelt::offer(ManifestLadder&& m) {
    TASTY_SEAT_BODY(LoadBelt);
    manifest_.emplace(std::move(m));
}

void LoadBelt::offer(CompanionWalk&& c) {
    TASTY_SEAT_BODY(LoadBelt);
    companion_walk_.emplace(std::move(c));
}

void LoadBelt::offer(LoadWalk&& w, proto::ActKey gen) {
    TASTY_SEAT_BODY(LoadBelt);
    walk_.emplace(std::move(w));
    walk_gen_ = gen;
    walk_status_.state = cores::MountState::Pending;
}

void LoadBelt::hold(const SaveStateHold& h) {
    TASTY_SEAT_BODY(LoadBelt);
    ss_hold_ = h;
}

void LoadBelt::gate(const PiecesGate& g) {
    TASTY_SEAT_BODY(LoadBelt);
    gate_ = g;
}

void LoadBelt::refuse_walk(proto::ActKey gen) noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    walk_status_ = cores::MountStatus{.act = gen, .state = cores::MountState::Failed};
}

LoadBelt::Closed LoadBelt::step_role(
    RungSlot slot,
    IRungHost& host,
    proto::BindGeneration conf_gen
) {
    TASTY_SEAT_BODY(LoadBelt);

    const infra::OptRef<Rung> live = rung_(slot);
    if (!live)
        return {};
    const Rung::Pass pass = live->step(edges_, host);
    return settle_(slot, pass, host.io(), conf_gen);
}

void LoadBelt::step_companion(IRungHost& host) {
    TASTY_SEAT_BODY(LoadBelt);
    if (!companion_walk_)
        return;
    if (companion_walk_->step(edges_, host) == Rung::Pass::Done)
        companion_walk_.reset();
}

LoadBelt::Wait LoadBelt::role_wait(
    RungSlot slot,
    const LinkTxChannel<SeatTag::Main>& inbox
) const noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    const infra::OptRef<const Rung> live = rung_(slot);
    if (!live)
        return Wait::None;
    return live->wants_pass(inbox, edges_.level) ? Wait::Now : Wait::Later;
}

infra::OptRef<const LoadBelt::SaveStateHold> LoadBelt::savestate_hold() const noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    return ss_hold_ ? infra::OptRef<const SaveStateHold>{*ss_hold_}
                    : infra::OptRef<const SaveStateHold>{};
}

std::optional<LoadBelt::SaveStateHold> LoadBelt::take_savestate_hold() noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    return std::exchange(ss_hold_, std::nullopt);
}

infra::OptRef<const LoadBelt::PiecesGate> LoadBelt::pieces_gate() const noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    return gate_ ? infra::OptRef<const PiecesGate>{*gate_} : infra::OptRef<const PiecesGate>{};
}

void LoadBelt::open_gate() noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    gate_.reset();
}

bool LoadBelt::refuse_gated(OwnerIo& io) {
    TASTY_SEAT_BODY(LoadBelt);
    if (!gate_)
        return false;
    gate_.reset();
    pieces_.reset();
    io.tally.files_failed.add();
    return true;
}

bool LoadBelt::addons_after_owed() const noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    return !addons_ && addons_after_.has_value();
}

void LoadBelt::promote_addons_after() noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    if (!addons_after_owed())
        return;
    addons_ = std::move(addons_after_);
    addons_after_.reset();
}

std::optional<Answered<cores::MountStatus>> LoadBelt::take_walk_answer() noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    return std::exchange(walk_answered_, std::nullopt);
}

void LoadBelt::cancel(OwnerIo& io) noexcept {
    TASTY_SEAT_BODY(LoadBelt);

    const bool bar_up = load_
        || (manifest_ && manifest_->pc() == ManifestLadder::Pc::Window)
        || (walk_ && walk_->pc() == LoadWalk::Pc::Rung);
    if (pieces_)
        pieces_->abandon(io);
    pieces_.reset();
    gate_.reset();
    addons_.reset();
    ss_hold_.reset();
    addons_after_.reset();

    manifest_.reset();
    if (load_) {
        load_.reset();
        io.windows.cancelled();
        io.windows.publish();
    }
    walk_gen_ = {};
    walk_answered_.reset();
    walk_status_ = cores::MountStatus{};
    if (walk_) {
        walk_.reset();
        io.windows.cancelled();
        io.windows.publish();
    }
    if (bar_up)
        io.events.push(Event::ProgressUpdate{}, Event::Head{ERR_SITE(), {}, kUncaused});
}

void LoadBelt::drop_manifest() noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    manifest_.reset();
}

void LoadBelt::drop_companion() noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    companion_walk_.reset();
}

RungMask LoadBelt::live() const noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    RungMask m{};
    if (addons_)
        m.insert(RungSlot::Addons);
    if (addons_after_)
        m.insert(RungSlot::AddonsAfter);
    if (ss_hold_)
        m.insert(RungSlot::SavestateHold);
    if (pieces_)
        m.insert(RungSlot::Pieces);
    if (load_)
        m.insert(RungSlot::Load);
    if (manifest_)
        m.insert(RungSlot::Manifest);
    if (walk_)
        m.insert(RungSlot::Walk);
    if (companion_walk_)
        m.insert(RungSlot::Companion);
    return m;
}

template <class Self>
auto LoadBelt::rung_in_(Self& self, RungSlot slot) noexcept {
    using R = std::conditional_t<std::is_const_v<Self>, const Rung, Rung>;
    const auto live = [](auto& o) noexcept {
        return o ? infra::OptRef<R>{*o} : infra::OptRef<R>{};
    };
    switch (slot) {
        case RungSlot::Addons:
            return live(self.addons_);
        case RungSlot::Pieces:
            return self.gate_ ? infra::OptRef<R>{} : live(self.pieces_);
        case RungSlot::Load:
            return live(self.load_);
        case RungSlot::Manifest:
            return live(self.manifest_);
        case RungSlot::Walk:
            return live(self.walk_);
        case RungSlot::Companion:
            return live(self.companion_walk_);
        case RungSlot::BootLadder:
        case RungSlot::SavestateHold:
        case RungSlot::SaveMount:
        case RungSlot::AddonsAfter:
        case RungSlot::ServantGate:
        case RungSlot::Watch:
        case RungSlot::Sidecars:
        case RungSlot::StartChain:
        case RungSlot::kCount:
            break;
    }
    return infra::OptRef<R>{};
}

infra::OptRef<Rung> LoadBelt::rung_(RungSlot slot) noexcept {
    return rung_in_(*this, slot);
}

infra::OptRef<const Rung> LoadBelt::rung_(RungSlot slot) const noexcept {
    return rung_in_(*this, slot);
}

LoadBelt::Closed LoadBelt::settle_(
    RungSlot slot,
    Rung::Pass pass,
    OwnerIo& io,
    proto::BindGeneration conf_gen
) {
    switch (slot) {
        case RungSlot::Addons:
            return close_addons_(pass, io);
        case RungSlot::Pieces:
            return close_pieces_(pass, io);
        case RungSlot::Load:
            return close_load_(pass, io, conf_gen);
        case RungSlot::Manifest:
            return close_manifest_(pass, io, conf_gen);
        case RungSlot::Walk:
            return close_walk_(pass, io, conf_gen);
        case RungSlot::Companion:
            if (pass == Rung::Pass::Done)
                companion_walk_.reset();
            return {};
        case RungSlot::BootLadder:
        case RungSlot::SavestateHold:
        case RungSlot::SaveMount:
        case RungSlot::AddonsAfter:
        case RungSlot::ServantGate:
        case RungSlot::Watch:
        case RungSlot::Sidecars:
        case RungSlot::StartChain:
        case RungSlot::kCount:
            return {};
    }
    return {};
}

LoadBelt::Closed LoadBelt::close_addons_(Rung::Pass pass, OwnerIo& io) {
    if (pass == Rung::Pass::Waiting)
        return {};
    io.tally.addons_sent.add(addons_->sent());
    io.tally.addons_missing.add(addons_->missing());
    if (addons_->image_sent())
        io.tally.ram_images_sent.add();
    if (addons_->image_failed()) {
        io.tally.ram_images_declined.add();
        io.events.push(
            Event::RamImageDeclined{.why = Errc::io},
            Event::Head{ERR_SITE(), {}, kUncaused}
        );
    }
    addons_.reset();
    return {.edge = Closed::Edge::AddonsClosed};
}

bool LoadBelt::tell(cores::LoadNotice notice, proto::BindGeneration conf_gen) noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    const std::optional<CoreNotice> told = CoreNotice::of(notice, conf_gen);
    if (told)
        edges_.notices.publish(*told);
    return told.has_value();
}

LoadBelt::Closed LoadBelt::close_pieces_(Rung::Pass pass, OwnerIo& io) {
    if (pass == Rung::Pass::Done) {
        if (!pieces_->resumed())
            io.tally.files_loaded.add();

        Closed sent{.edge = Closed::Edge::PiecesSent, .run = std::move(pieces_)};
        pieces_.reset();
        return sent;
    }
    if (pass != Rung::Pass::Failed)
        return {};
    io.tally.files_failed.add();

    const bool owes = !pieces_->resumed();
    pieces_.reset();
    return {.edge = owes ? Closed::Edge::ContentFailed : Closed::Edge::RestEnded};
}

LoadBelt::Closed LoadBelt::close_load_(
    Rung::Pass pass,
    OwnerIo& io,
    proto::BindGeneration conf_gen
) {
    if (pass != Rung::Pass::Done && pass != Rung::Pass::Failed)
        return {};
    Closed closed{.edge = Closed::Edge::ContentFailed};
    if (pass == Rung::Pass::Done) {
        (void)tell(load_->notice(), conf_gen);
        closed.edge = Closed::Edge::ContentLoaded;
        closed.landed = Landed{.key = load_->key(), .mark = load_->game_mark()};
        (void)closed.landed->path.assign(load_->path());
    }
    load_.reset();
    if (closed.landed) {
        io.tally.files_loaded.add();
        io.windows.opened();
    } else {
        io.tally.files_failed.add();
    }
    io.windows.publish();
    return closed;
}

LoadBelt::Closed LoadBelt::close_manifest_(
    Rung::Pass pass,
    OwnerIo& io,
    proto::BindGeneration conf_gen
) {
    io.windows.publish();
    if (pass == Rung::Pass::Failed) {
        const Errc why = manifest_->failure();
        manifest_.reset();
        return {.edge = Closed::Edge::ManifestFailed, .why = why};
    }
    if (pass != Rung::Pass::Done)
        return {};

    if (!manifest_->error().empty()) {
        io.tally.manifest_errors.add();
        const bool told = tell(
            {.text = manifest_->error(), .hold = cores::NoticeHold::Error},
            conf_gen
        );
        io.events.push(
            Event::InfoRequest{.id = InfoId::RomLoadFailed, .api_only = told, .gen = conf_gen},
            Event::Head{ERR_SITE(), {}, kUncaused}
        );
    }
    manifest_.reset();
    return {.edge = Closed::Edge::ManifestDone};
}

LoadBelt::Closed LoadBelt::close_walk_(
    Rung::Pass pass,
    OwnerIo& io,
    proto::BindGeneration conf_gen
) {
    if (pass != Rung::Pass::Done && pass != Rung::Pass::Failed)
        return {};
    const bool done = pass == Rung::Pass::Done;

    const cores::LoadNotice said = walk_->notice();
    const bool told = (done || said.hold != cores::NoticeHold::Summary) && tell(said, conf_gen);

    const Errc why = walk_->refused() ? Errc::bad_format : Errc::io;
    if (done) {
        io.tally.files_loaded.add();
    } else {
        io.tally.files_failed.add();
        if (walk_->refused() || walk_->stalled()) {
            io.events.push(
                Event::InfoRequest{.id = InfoId::RomLoadFailed, .api_only = told, .gen = conf_gen},
                Event::Head{ERR_SITE(), {}, kUncaused}
            );
        }
    }
    if (walk_gen_) {
        walk_status_ = cores::MountStatus{
            .act = walk_gen_,
            .state = done ? cores::MountState::Done : cores::MountState::Failed
        };
        walk_answered_ = Answered<cores::MountStatus>{.gen = walk_gen_, .value = walk_status_};
        walk_gen_ = {};
    }
    walk_.reset();
    return {.edge = done ? Closed::Edge::ContentLoaded : Closed::Edge::ContentFailed, .why = why};
}

}
