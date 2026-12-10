// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <utility>

#include "app/status_demand.h"
#include "infra/opt_ref.h"
#include "infra/percent.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "os/host_values.h"
#include "proto/types.h"

namespace mister::app {

struct SpaceUse {
    TASTY_SEAT_EXEMPT(component);
    proto::FileSize total{};
    proto::FileSize free{};
    friend constexpr bool operator==(SpaceUse, SpaceUse) = default;
};

struct VitalsMount {
    TASTY_SEAT_EXEMPT(component);
    os::MountRow row{};
    std::optional<SpaceUse> space{};
    bool holds_games = false;
};

struct VitalsCard {
    TASTY_SEAT_EXEMPT(component);
    proto::FileSize size{};
    os::CardName name{};
    os::CardMaker maker{};
};

struct HostVitals {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kCpus = 4;
    static constexpr std::size_t kMounts = 8;

    std::optional<os::Uptime> uptime{};

    std::array<std::optional<infra::Percent>, kCpus> cpu_load{};
    std::optional<os::CpuKhz> cpu_speed{};
    std::optional<SpaceUse> memory{};

    std::array<std::optional<VitalsMount>, kMounts> mounts{};
    std::optional<VitalsCard> card{};
    os::TimeFacts time{};
};

static_assert(std::is_trivially_copyable_v<HostVitals>);

using HostVitalsCell = xthread::Telemetry<HostVitals, SeatTag::Diag>;

class HostVitalsChannel {
    TASTY_SEAT_MEDIATOR(Ui, Diag);

    struct Cells {
        HostVitalsCell vitals{};
        StatusDemandCell demand{};
    };

public:
    class Viewer {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Viewer() noexcept = default;

        [[nodiscard]] explicit operator bool() const noexcept { return cells_.has_value(); }

        void want(StatusDemand demand) noexcept {
            if (!cells_.has_value() || (published_ && demand == last_))
                return;
            cells_->demand.publish(demand);
            last_ = demand;
            published_ = true;
        }

        [[nodiscard]] std::optional<HostVitals> take() noexcept {
            return cells_.has_value() ? vitals_.take_if_changed(cells_->vitals) : std::nullopt;
        }

        [[nodiscard]] bool pending() const noexcept {
            return cells_.has_value() && vitals_.unread(cells_->vitals);
        }

    private:
        friend class HostVitalsChannel;

        explicit Viewer(Cells& cells) noexcept : cells_(cells) {}

        infra::OptRef<Cells> cells_{};
        HostVitalsCell::Reader vitals_{};
        StatusDemand last_{};
        bool published_ = false;
    };

    class Server {
        TASTY_SEAT_RESIDENT(Diag);

    public:
        Server() noexcept = default;

        [[nodiscard]] explicit operator bool() const noexcept { return cells_.has_value(); }

        [[nodiscard]] StatusDemand demand() noexcept {
            if (!cells_.has_value())
                return StatusDemand{};
            if (const std::optional<StatusDemand> d = demand_.take_if_changed(cells_->demand))
                newest_ = *d;
            return newest_;
        }

        void publish(const HostVitals& v) noexcept {
            if (cells_.has_value())
                cells_->vitals.publish(v);
        }

    private:
        friend class HostVitalsChannel;

        explicit Server(Cells& cells) noexcept : cells_(cells) {}

        infra::OptRef<Cells> cells_{};
        StatusDemandCell::Reader demand_{};
        StatusDemand newest_{};
    };

    HostVitalsChannel() noexcept = default;
    HostVitalsChannel(const HostVitalsChannel&) = delete;
    HostVitalsChannel& operator=(const HostVitalsChannel&) = delete;

    [[nodiscard]] Viewer viewer() noexcept {
        if (std::exchange(viewer_minted_, true))
            return Viewer{};
        return Viewer{cells_};
    }

    [[nodiscard]] Server server() noexcept {
        if (std::exchange(server_minted_, true))
            return Server{};
        return Server{cells_};
    }

private:
    Cells cells_{};
    bool viewer_minted_ = false;
    bool server_minted_ = false;
};

}
