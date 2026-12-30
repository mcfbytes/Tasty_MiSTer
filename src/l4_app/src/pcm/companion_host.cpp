// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pcm/companion_host.h"

#include <cstddef>
#include <optional>
#include <utility>

namespace mister::app::pcm {

void CompanionHost::install(cores::ServantSet set) noexcept {
    servants_ = std::move(set);
}

void CompanionHost::apply_pending() noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    while (const std::optional<CompanionBind> m = wires_.binds.pop())
        infra::dispatch<infra::AllRouted>(*m, *this);
}

void CompanionHost::on(const CompanionBind::Attach& a) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (held_)
        held_->release();
    held_ = infra::opt_ref_of(servants_[a.servant].get());
    if (held_)
        held_->begin_core();
    bound_gen_ = proto::CompanionBindGen::none();
    told_ = noted_;
    attaches_.add();
}

void CompanionHost::on(const CompanionBind::Bind& b) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (!held_) {
        unheld_.add();
        return;
    }
    held_->rebind(b.stem.view(), b.present);
    bound_gen_ = b.gen;
    applied_.add();
}

infra::OptRef<cores::IMailboxServant> CompanionHost::noted_by_(proto::ActKey key) noexcept {
    if (!held_) {
        unheld_.add();
        return {};
    }
    noted_ = key;
    return held_;
}

void CompanionHost::on(const CompanionBind::Opening& n) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (const auto servant = noted_by_(n.key))
        servant->opening(n.index);
}

void CompanionHost::on(const CompanionBind::Withdrawn& n) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (const auto servant = noted_by_(n.key))
        servant->withdrawn(n.index);
}

void CompanionHost::on(const CompanionBind::Loaded& n) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (const auto servant = noted_by_(n.key))
        servant->loaded(n.index, n.choice, n.path.view());
}

void CompanionHost::on(const CompanionBind::Unloaded& n) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (const auto servant = noted_by_(n.key))
        servant->unloaded(n.index);
}

void CompanionHost::on(const CompanionBind::Mounted& n) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (const auto servant = noted_by_(n.key))
        servant->mounted(n.index, n.path.view());
}

void CompanionHost::publish_settled() noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    cores::ServantSettled next = published_;
    next.saving = held_ ? held_->save_in_hand() : std::nullopt;
    if (held_)
        next.failed = held_->saves_failed();
    if (held_ && noted_ != told_ && held_->settled_down()) {
        told_ = noted_;
        next.key = noted_;
    }
    publish_(next);
}

void CompanionHost::publish_(const cores::ServantSettled& next) noexcept {
    if (next == published_)
        return;
    const bool wakes = next.key != published_.key
        || next.failed != published_.failed
        || (published_.saving && !next.saving);
    published_ = next;
    wires_.settled.publish(published_);
    if (wakes)
        main_wake_.flag().kick_if_armed();
}

void CompanionHost::misrouted(const CompanionBind&) noexcept {
    TASTY_SEAT_BODY(CompanionHost);
}

infra::OptRef<cores::IMailboxServant> CompanionHost::servant(
    proto::CompanionBindGen gen
) const noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (gen == bound_gen_ && !gen.is_none())
        return held_;
    return {};
}

bool CompanionHost::awaits_bind(proto::CompanionBindGen gen) const noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    return gen != bound_gen_ && gen.at_or_past(bound_gen_);
}

void CompanionHost::refill_one() noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (held_)
        held_->refill_one();
}

bool CompanionHost::rest() const noexcept {
    return wires_.binds.empty() && (!held_ || held_->rest());
}

void CompanionHost::release() noexcept {
    TASTY_SEAT_BODY(CompanionHost);
    if (!held_)
        return;
    held_->release();

    cores::ServantSettled next = published_;
    next.saving.reset();
    publish_(next);
}

}
