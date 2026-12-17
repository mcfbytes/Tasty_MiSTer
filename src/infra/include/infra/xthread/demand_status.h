// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <type_traits>

#include "infra/mint_guard.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::infra::xthread {

template <class Demand, class DemandOwner, class Status, class StatusOwner>
struct DemandStatusCells {
    TASTY_SEAT_MEDIATOR(Any, Any);
    static_assert(
        DemandOwner::kSeatDecl != SeatTag::Unbound
            && StatusOwner::kSeatDecl != SeatTag::Unbound
            && DemandOwner::kSeatDecl != StatusOwner::kSeatDecl,
        "a crossing names two seats"
    );
    static_assert(
        std::is_nothrow_default_constructible_v<Demand>,
        "an end that has heard nothing answers the default demand"
    );

    using DemandCell = Telemetry<Demand, DemandOwner::kSeatDecl>;
    using StatusCell = Telemetry<Status, StatusOwner::kSeatDecl>;

    StatusCell status{};
    DemandCell demand{};
};

template <class Demand, class DemandOwner, class Status, class StatusOwner>
class DemandStatus;

template <class Demand, class DemandOwner, class Status, class StatusOwner>
class DemandViewer {
    TASTY_SEAT_FROM(DemandOwner);
    using Cells = DemandStatusCells<Demand, DemandOwner, Status, StatusOwner>;

public:
    DemandViewer() noexcept = default;

    [[nodiscard]] explicit operator bool() const noexcept { return cells_.has_value(); }

    void want(Demand wanted) noexcept {
        if (!cells_.has_value() || (published_ && wanted == last_))
            return;
        cells_->demand.publish(wanted);
        last_ = wanted;
        published_ = true;
    }

    [[nodiscard]] std::optional<Status> take() noexcept {
        return cells_.has_value() ? status_.take_if_changed(cells_->status) : std::nullopt;
    }

    [[nodiscard]] bool pending() const noexcept {
        return cells_.has_value() && status_.unread(cells_->status);
    }

private:
    friend class DemandStatus<Demand, DemandOwner, Status, StatusOwner>;

    explicit DemandViewer(Cells& cells) noexcept : cells_(cells) {}

    OptRef<Cells> cells_{};
    typename Cells::StatusCell::Reader status_{};
    Demand last_{};
    bool published_ = false;
};

template <class Demand, class DemandOwner, class Status, class StatusOwner>
class DemandServer {
    TASTY_SEAT_FROM(StatusOwner);
    using Cells = DemandStatusCells<Demand, DemandOwner, Status, StatusOwner>;

public:
    DemandServer() noexcept = default;

    [[nodiscard]] explicit operator bool() const noexcept { return cells_.has_value(); }

    [[nodiscard]] Demand demand() noexcept {
        if (!cells_.has_value())
            return Demand{};
        if (const std::optional<Demand> d = demand_.take_if_changed(cells_->demand))
            newest_ = *d;
        return newest_;
    }

    void publish(const Status& s) noexcept {
        if (cells_.has_value())
            cells_->status.publish(s);
    }

private:
    friend class DemandStatus<Demand, DemandOwner, Status, StatusOwner>;

    explicit DemandServer(Cells& cells) noexcept : cells_(cells) {}

    OptRef<Cells> cells_{};
    typename Cells::DemandCell::Reader demand_{};
    Demand newest_{};
};

template <class Demand, class DemandOwner, class Status, class StatusOwner>
class DemandStatus {
    TASTY_SEAT_MEDIATOR(Any, Any);
    using Cells = DemandStatusCells<Demand, DemandOwner, Status, StatusOwner>;

public:
    using DemandCell = typename Cells::DemandCell;
    using StatusCell = typename Cells::StatusCell;
    using Viewer = DemandViewer<Demand, DemandOwner, Status, StatusOwner>;
    using Server = DemandServer<Demand, DemandOwner, Status, StatusOwner>;

    DemandStatus() noexcept = default;
    DemandStatus(const DemandStatus&) = delete;
    DemandStatus& operator=(const DemandStatus&) = delete;

    [[nodiscard]] Viewer viewer() noexcept {
        return minted_.mint(MintGuard::End::first) ? Viewer{cells_} : Viewer{};
    }

    [[nodiscard]] Server server() noexcept {
        return minted_.mint(MintGuard::End::second) ? Server{cells_} : Server{};
    }

private:
    Cells cells_{};
    MintGuard minted_{};
};

}
