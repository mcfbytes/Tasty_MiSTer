// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <deque>
#include <optional>

#include "app/negotiated_core.h"
#include "app/owner_io.h"
#include "app/path_text.h"
#include "app/pcm/companion_bind.h"
#include "app/pcm/companion_host.h"
#include "app/servant_gens.h"
#include "app/slot_holding.h"
#include "cores/load_choice.h"
#include "cores/mailbox_servant_row.h"
#include "cores/save_owners.h"
#include "cores/servant_settled.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/mailbox_poll.h"
#include "proto/types.h"

namespace mister::app {

class MachineServant {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Wiring {
        const cores::ServantSettledCell& settled;
        infra::OptRef<pcm::CompanionHost::Binds> binds;
    };

    struct Landing {
        proto::WideIoIndex index{};
        cores::LoadChoice choice{};
        PathText path{};
        SlotSource source = SlotSource::User;
    };

    explicit MachineServant(const Wiring& w) noexcept : settled_(w.settled), binds_(w.binds) {}

    MachineServant(const MachineServant&) = delete;
    MachineServant& operator=(const MachineServant&) = delete;

    void make(const NegotiatedCore& core, OwnerIo& io);
    void withdraw(OwnerIo& io) noexcept;

    void drop() noexcept;

    [[nodiscard]] bool present() const noexcept {
        return attached_ && tie_ == cores::ServantTie::Machine;
    }

    [[nodiscard]] const std::optional<cores::SaveOwnersRow>& save_owners() const noexcept {
        return save_owners_;
    }

    [[nodiscard]] proto::CompanionBindGen gen() const noexcept { return gen_; }

    void order_reset(ServantGens& gens);

    [[nodiscard]] proto::ActKey opening(proto::WideIoIndex index, OwnerIo& io);
    void unloaded(proto::WideIoIndex index, OwnerIo& io);

    void mounted(proto::IoIndex index, const PathText& path, OwnerIo& io);

    void land_later(const Landing& landing);

    void land(bool served, OwnerIo& io);

    void refuse_landing(OwnerIo& io);

    [[nodiscard]] const std::optional<Landing>& landing() const noexcept { return landing_; }

    void step(OwnerIo& io);

    [[nodiscard]] bool owes() const noexcept { return !owed_.empty(); }

    [[nodiscard]] bool settled(proto::ActKey key) const noexcept;

private:
    struct Owed {
        pcm::CompanionBind message{};
        proto::MailboxPoll poll = proto::MailboxPoll::Keep;
        bool posted = false;
    };

    void owe_(const pcm::CompanionBind& message, proto::MailboxPoll poll);

    const cores::ServantSettledCell& settled_;
    infra::OptRef<pcm::CompanionHost::Binds> binds_;
    bool attached_ = false;
    cores::ServantTie tie_ = cores::ServantTie::Companion;
    std::optional<cores::SaveOwnersRow> save_owners_{};
    proto::CompanionBindGen gen_{};
    std::deque<Owed> owed_{};
    std::optional<Landing> landing_{};
};

}
