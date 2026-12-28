// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/load_belt.h"

#include <algorithm>
#include <type_traits>
#include <utility>

#include "app/event.h"
#include "infra/prelude.h"

namespace mister::app {

bool LoadBelt::offer(BeltOrders&& orders) {
    TASTY_SEAT_BODY(LoadBelt);
    if (orders.addons_after)
        addons_after_.emplace(std::move(*orders.addons_after));
    if (orders.addons)
        addons_.emplace(std::move(*orders.addons));
    const bool steps = orders.pieces || orders.load || orders.walk;
    if (steps && any_live(kLoaderBusy)) {
        tally_.belt_offers_refused.add();
        tally_.files_failed.add();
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

void LoadBelt::step(Host& host, cores::ILadderHost& ladder) {
    TASTY_SEAT_BODY(LoadBelt);
    for (const RungRow& row : kRungRows) {
        switch (row.source) {
            case RungSource::Held:
                host.step_held(row.slot);
                break;
            case RungSource::Role: {

                const infra::OptRef<Rung> live = rung_(row.slot);
                if (!live)
                    break;
                settle_(row.slot, live->step(edges_, ladder), host);
                break;
            }
        }
    }
}

void LoadBelt::step_companion(Host& host, cores::ILadderHost& ladder) {
    TASTY_SEAT_BODY(LoadBelt);
    if (!companion_walk_)
        return;
    settle_(RungSlot::Companion, companion_walk_->step(edges_, ladder), host);
}

LoadBelt::Wait LoadBelt::wait(const Host& host) const noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    Wait soonest = Wait::None;
    for (const RungRow& row : kRungRows) {
        Wait w = Wait::None;
        switch (row.source) {
            case RungSource::Held:
                w = host.held_wait(row.slot);
                break;
            case RungSource::Role:
                if (const infra::OptRef<const Rung> live = rung_(row.slot)) {
                    w = live->wants_pass(edges_.inbox, edges_.level) ? Wait::Now : Wait::Later;
                }
                break;
        }
        soonest = std::max(soonest, w);
    }
    return soonest;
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

void LoadBelt::refuse_gated(Host& host) {
    TASTY_SEAT_BODY(LoadBelt);
    if (!gate_)
        return;
    gate_.reset();
    pieces_.reset();
    tally_.files_failed.add();
    host.content_failed(Errc::would_block);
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

void LoadBelt::cancel() noexcept {
    TASTY_SEAT_BODY(LoadBelt);
    if (pieces_)
        pieces_->abandon(edges_);
    pieces_.reset();
    gate_.reset();
    addons_.reset();
    ss_hold_.reset();
    addons_after_.reset();

    manifest_.reset();
    if (load_) {
        load_.reset();
        edges_.windows.cancelled();
        edges_.windows.publish();
        auto events = edges_.events;
        events.push(Event::ProgressUpdate{}, Event::Head{ERR_SITE(), {}, kUncaused});
    }
    walk_gen_ = {};
    walk_answered_.reset();
    walk_status_ = cores::MountStatus{};
    if (walk_) {
        walk_.reset();
        edges_.windows.cancelled();
        edges_.windows.publish();
    }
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

void LoadBelt::settle_(RungSlot slot, Rung::Pass pass, Host& host) {
    switch (slot) {
        case RungSlot::Addons:
            return close_addons_(pass, host);
        case RungSlot::Pieces:
            return close_pieces_(pass, host);
        case RungSlot::Load:
            return close_load_(pass, host);
        case RungSlot::Manifest:
            return close_manifest_(pass, host);
        case RungSlot::Walk:
            return close_walk_(pass, host);
        case RungSlot::Companion:
            if (pass == Rung::Pass::Done)
                companion_walk_.reset();
            return;
        case RungSlot::BootLadder:
        case RungSlot::SavestateHold:
        case RungSlot::SaveMount:
        case RungSlot::AddonsAfter:
        case RungSlot::ServantGate:
        case RungSlot::Watch:
        case RungSlot::Sidecars:
        case RungSlot::StartChain:
        case RungSlot::kCount:
            return;
    }
}

void LoadBelt::close_addons_(Rung::Pass pass, Host& host) {
    if (pass == Rung::Pass::Waiting)
        return;
    tally_.addons_sent.add(addons_->sent());
    tally_.addons_missing.add(addons_->missing());
    if (addons_->image_sent())
        tally_.ram_images_sent.add();
    if (addons_->image_failed()) {
        tally_.ram_images_declined.add();
        auto events = edges_.events;
        events.push(
            Event::RamImageDeclined{.why = Errc::io},
            Event::Head{ERR_SITE(), {}, kUncaused}
        );
    }
    addons_.reset();
    host.addons_closed();
}

bool LoadBelt::tell_(cores::LoadNotice notice, const Host& host) noexcept {
    const std::optional<CoreNotice> told = CoreNotice::of(notice, host.conf_gen());
    if (told)
        edges_.notices.publish(*told);
    return told.has_value();
}

void LoadBelt::close_pieces_(Rung::Pass pass, Host& host) {
    if (pass == Rung::Pass::Done) {
        if (pieces_->resumed()) {
            host.rest_ended();
        } else {
            tally_.files_loaded.add();
            host.content_loaded();
        }
        (void)tell_(pieces_->notice(), host);

        FileTxPieces done = std::move(*pieces_);
        pieces_.reset();
        host.last_piece_sent(done);
        return;
    }
    if (pass != Rung::Pass::Failed)
        return;
    tally_.files_failed.add();

    const bool owes = !pieces_->resumed();
    pieces_.reset();
    if (owes)
        host.content_failed(Errc::io);
    else
        host.rest_ended();
}

void LoadBelt::close_load_(Rung::Pass pass, Host& host) {
    if (pass != Rung::Pass::Done && pass != Rung::Pass::Failed)
        return;
    if (pass == Rung::Pass::Done)
        (void)tell_(load_->notice(), host);
    load_.reset();
    if (pass == Rung::Pass::Done) {
        tally_.files_loaded.add();
        edges_.windows.opened();
        host.content_loaded();
    } else {
        tally_.files_failed.add();
        host.content_failed(Errc::io);
    }
    edges_.windows.publish();
}

void LoadBelt::close_manifest_(Rung::Pass pass, Host& host) {
    edges_.windows.publish();
    if (pass == Rung::Pass::Failed) {
        const Errc why = manifest_->failure();
        manifest_.reset();
        host.manifest_failed(why);
        return;
    }
    if (pass != Rung::Pass::Done)
        return;

    if (!manifest_->error().empty()) {
        tally_.manifest_errors.add();
        const bool told = tell_(
            {.text = manifest_->error(), .hold = cores::NoticeHold::Error},
            host
        );
        auto events = edges_.events;
        events.push(
            Event::InfoRequest{.id = InfoId::RomLoadFailed, .api_only = told},
            Event::Head{ERR_SITE(), {}, kUncaused}
        );
    }
    manifest_.reset();
    host.manifest_done();
}

void LoadBelt::close_walk_(Rung::Pass pass, Host& host) {
    if (pass != Rung::Pass::Done && pass != Rung::Pass::Failed)
        return;

    const cores::LoadNotice said = walk_->notice();
    const bool told = (pass == Rung::Pass::Done || said.hold != cores::NoticeHold::Summary)
        && tell_(said, host);
    if (pass == Rung::Pass::Done) {
        tally_.files_loaded.add();
        host.content_loaded();
    } else {
        tally_.files_failed.add();
        if (walk_->refused() || walk_->stalled()) {
            auto events = edges_.events;
            events.push(
                Event::InfoRequest{.id = InfoId::RomLoadFailed, .api_only = told},
                Event::Head{ERR_SITE(), {}, kUncaused}
            );
        }

        host.content_failed(walk_->refused() ? Errc::bad_format : Errc::io);
    }
    if (walk_gen_) {
        walk_status_ = cores::MountStatus{
            .act = walk_gen_,
            .state = pass == Rung::Pass::Done ? cores::MountState::Done : cores::MountState::Failed
        };
        walk_answered_ = Answered<cores::MountStatus>{.gen = walk_gen_, .value = walk_status_};
        walk_gen_ = {};
    }
    walk_.reset();
}

}
