// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/machine_servant.h"

#include <utility>

#include "cores/registry.h"
#include "infra/message_sum.h"
#include "proto/link_op.h"

namespace mister::app {

void MachineServant::make() {
    TASTY_SEAT_BODY(MachineServant);
    withdraw();
    if (!binds_)
        return;
    const auto hint = negotiated_.made_with_manifest() ? cores::LoadHint::XmlManifest
                                                       : cores::LoadHint::None;
    const auto row = cores::find_core(negotiated_.core_name().view(), hint);
    if (!row || !row->has_mailbox_servant())
        return;
    if (row->mailbox_servant.tie == cores::ServantTie::Companion)
        return;
    tie_ = row->mailbox_servant.tie;
    attached_ = binds_->push(
        infra::make<pcm::CompanionBind>(
            pcm::CompanionBind::Attach{.servant = row->mailbox_servant.id}
        )
    );
    if (attached_)
        save_owners_ = row->mailbox_servant.save_owners;
    else
        tally_.companion_attach_refusals.add();
}

void MachineServant::withdraw() noexcept {
    TASTY_SEAT_BODY(MachineServant);
    drop();
    if (!attached_)
        return;
    if (!binds_->push(
            infra::make<pcm::CompanionBind>(
                pcm::CompanionBind::Attach{.servant = cores::ServantId::None}
            )
        ))
        tally_.companion_attach_refusals.add();
    attached_ = false;
    save_owners_.reset();
}

void MachineServant::drop() noexcept {
    TASTY_SEAT_BODY(MachineServant);
    owed_.clear();
    landing_.reset();
}

void MachineServant::order_reset() {
    TASTY_SEAT_BODY(MachineServant);
    if (!attached_)
        return;
    owed_.clear();
    gen_ = gens_.next();
    owe_(
        infra::make<pcm::CompanionBind>(pcm::CompanionBind::Bind{.gen = gen_, .present = true}),
        proto::MailboxPoll::On
    );
}

proto::ActKey MachineServant::opening(proto::WideIoIndex index) {
    TASTY_SEAT_BODY(MachineServant);
    const proto::ActKey key = keys_.next();
    owe_(
        infra::make<pcm::CompanionBind>(pcm::CompanionBind::Opening{.key = key, .index = index}),
        proto::MailboxPoll::Keep
    );
    return key;
}

void MachineServant::unloaded(proto::WideIoIndex index) {
    TASTY_SEAT_BODY(MachineServant);
    owe_(
        infra::make<pcm::CompanionBind>(
            pcm::CompanionBind::Unloaded{.key = keys_.next(), .index = index}
        ),
        proto::MailboxPoll::Keep
    );
}

void MachineServant::mounted(proto::IoIndex index, const PathText& path) {
    TASTY_SEAT_BODY(MachineServant);
    owe_(
        infra::make<pcm::CompanionBind>(
            pcm::CompanionBind::Mounted{.key = keys_.next(), .path = path, .index = index}
        ),
        proto::MailboxPoll::Keep
    );
}

void MachineServant::land_later(const Landing& landing) {
    TASTY_SEAT_BODY(MachineServant);
    landing_ = landing;
}

void MachineServant::land(bool served) {
    TASTY_SEAT_BODY(MachineServant);
    const std::optional<Landing> l = std::exchange(landing_, std::nullopt);
    if (!l)
        return;
    if (!served)
        return unloaded(l->index);
    owe_(
        infra::make<pcm::CompanionBind>(pcm::CompanionBind::Loaded{
            .key = keys_.next(),
            .path = l->path,
            .index = l->index,
            .choice = l->choice
        }),
        proto::MailboxPoll::Keep
    );
}

void MachineServant::refuse_landing() {
    TASTY_SEAT_BODY(MachineServant);
    const std::optional<Landing> l = std::exchange(landing_, std::nullopt);
    if (!l)
        return;
    owe_(
        infra::make<pcm::CompanionBind>(
            pcm::CompanionBind::Withdrawn{.key = keys_.next(), .index = l->index}
        ),
        proto::MailboxPoll::Keep
    );
}

void MachineServant::step(LinkTxChannel<SeatTag::Main>& inbox) {
    TASTY_SEAT_BODY(MachineServant);
    while (!owed_.empty()) {
        Owed& next = owed_.front();
        if (!next.posted && !binds_->push(next.message))
            return;
        next.posted = true;
        const proto::LinkOp::MailboxWrite edge{.poll = next.poll, .gen = gen_};
        if (!inbox.push(edge))
            return;
        owed_.pop_front();
    }
}

bool MachineServant::settled(proto::ActKey key) const noexcept {
    TASTY_SEAT_BODY(MachineServant);
    const auto s = settled_.sample();
    return s && s.value.key.at_or_past(key);
}

void MachineServant::owe_(const pcm::CompanionBind& message, proto::MailboxPoll poll) {
    if (!attached_)
        return;
    owed_.push_back(Owed{.message = message, .poll = poll});
}

}
