// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/pcm/companion_bind.h"
#include "cores/save_owners.h"
#include "cores/servant_id.h"
#include "cores/servant_posts.h"
#include "cores/servant_settled.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/inbox.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "proto/types.h"

namespace mister::app::pcm {

class CompanionHost {
    TASTY_SEAT_RESIDENT(Pcm);

public:
    static constexpr std::size_t kBindDepth = 4;
    using Binds = xthread::
        Inbox<CompanionBind, kBindDepth, xthread::EventFdKick, SeatTag::Main, SeatTag::Pcm>;

    CompanionHost(
        xthread::WakeRef<SeatTag::Pcm> servant_wake,
        xthread::WakeRef<SeatTag::Main> main_wake
    ) noexcept
        : binds_(servant_wake),
          main_wake_(main_wake) {}

    CompanionHost(const CompanionHost&) = delete;
    CompanionHost& operator=(const CompanionHost&) = delete;

    void install(cores::ServantSet set) noexcept;

    [[nodiscard]] Binds& binds() noexcept { return binds_; }

    [[nodiscard]] const cores::ServantSettledCell& settled() const noexcept { return settled_; }

    [[nodiscard]] cores::ServantPosts posts() noexcept {
        return {
            .save_owners = infra::OptRef<cores::SaveOwnersCell>{save_owners_},
            .main_wake = infra::OptRef<xthread::WakeFlag>{main_wake_.flag()}
        };
    }

    [[nodiscard]] const cores::SaveOwnersCell& save_owners() const noexcept { return save_owners_; }

    void apply_pending() noexcept;

    [[nodiscard]] infra::OptRef<cores::IMailboxServant> servant(
        proto::CompanionBindGen gen
    ) const noexcept;

    [[nodiscard]] bool awaits_bind(proto::CompanionBindGen gen) const noexcept;

    void publish_settled() noexcept;
    void refill_one() noexcept;
    [[nodiscard]] bool rest() const noexcept;

    void release() noexcept;

    void on(const CompanionBind::Attach& a) noexcept;
    void on(const CompanionBind::Bind& b) noexcept;
    void on(const CompanionBind::Opening& n) noexcept;
    void on(const CompanionBind::Withdrawn& n) noexcept;
    void on(const CompanionBind::Loaded& n) noexcept;
    void on(const CompanionBind::Unloaded& n) noexcept;
    void on(const CompanionBind::Mounted& n) noexcept;
    void misrouted(const CompanionBind& m) noexcept;

    [[nodiscard]] std::uint32_t attaches() const noexcept { return attaches_.get(); }

    [[nodiscard]] std::uint32_t binds_applied() const noexcept { return applied_.get(); }

    [[nodiscard]] std::uint32_t binds_unheld() const noexcept { return unheld_.get(); }

private:
    [[nodiscard]] infra::OptRef<cores::IMailboxServant> noted_by_(proto::ActKey key) noexcept;

    void publish_(const cores::ServantSettled& next) noexcept;

    Binds binds_;
    xthread::WakeRef<SeatTag::Main> main_wake_;
    cores::SaveOwnersCell save_owners_{};
    cores::ServantSet servants_{};
    infra::OptRef<cores::IMailboxServant> held_{};
    proto::CompanionBindGen bound_gen_{};
    proto::ActKey noted_{};
    proto::ActKey told_{};
    cores::ServantSettled published_{};
    cores::ServantSettledCell settled_{};
    xthread::Counter attaches_, applied_, unheld_;
};

}
