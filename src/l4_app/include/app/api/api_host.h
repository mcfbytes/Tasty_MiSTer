// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>

#include "app/api/api_slot.h"
#include "app/api/api_client.h"
#include "app/api/api_request.h"
#include "app/api/api_topics.h"
#include "app/api/path_gate.h"
#include "infra/fixed_str.h"
#include "infra/json_line_out.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/connect/unix_stream_listener.h"
#include "os/deadline.h"
#include "os/epoll_set.h"
#include "svc/vfs.h"

namespace mister::app::api {

using BootId = infra::FixedStr<18, infra::StrFit::Reject>;

class ApiHost {
    TASTY_SEAT_RESIDENT(Api);

public:
    static constexpr std::size_t kMaxClients = 8;

    static constexpr infra::ParkTimeout kTick{100};

    static constexpr std::chrono::seconds kAcceptRest{1};

    struct Wiring {
        ApiChannel& channel;
        ApiTopics::Sources topics;
        const svc::Vfs& vfs;
        const os::IClock& clock;
        BootId boot_id{};
    };

    ApiHost(os::EpollSet epoll, os::connect::UnixStreamListener listener, const Wiring& w) noexcept;
    ApiHost(const ApiHost&) = delete;
    ApiHost& operator=(const ApiHost&) = delete;

    [[nodiscard]] const os::EpollSet& epoll() const noexcept { return epoll_; }

    void serve() noexcept;

    void stop() noexcept;

    [[nodiscard]] bool idle() const noexcept {
        return !acts_.returns_pending() && !topics_.notices_pending();
    }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept;

    [[nodiscard]] infra::Tally clients() const noexcept;

    [[nodiscard]] infra::Tally served() const noexcept { return served_; }

    [[nodiscard]] infra::Tally turned_away() const noexcept { return turned_away_; }

private:
    using Instant = ApiClient::Instant;
    using Clients = std::array<std::unique_ptr<ApiClient>, kMaxClients>;

    void accept_(Instant now) noexcept;
    void take_ready_(Instant now) noexcept;
    void reap_acts_() noexcept;
    void run_lines_(ApiClient& client, Instant now) noexcept;

    [[nodiscard]] bool handle_(ApiClient& client, std::string_view line) noexcept;
    void greet_(ApiClient& client, const ApiRequest& request) noexcept;
    void tell_state_(ApiClient& client, const ApiRequest& request) noexcept;

    void act_(ApiClient& client, ApiRequest& request) noexcept;
    void tell_topics_(ApiClient& client) noexcept;

    void refuse_(ApiClient& client, const RequestRefusal& why) noexcept;
    void refuse_(
        ApiClient& client,
        const RequestId& id,
        ApiReason reason,
        std::optional<Errc> code = std::nullopt
    ) noexcept;
    void refuse_framing_(ApiClient& client) noexcept;
    void answer_(ApiClient& client, const RequestId& id, const ApiAnswer& answer) noexcept;
    void begin_(const std::optional<RequestId>& id) noexcept;
    void send_(ApiClient& client) noexcept;

    [[nodiscard]] infra::OptRef<ApiClient> client_of_(ClientKey key) noexcept;
    [[nodiscard]] infra::OptRef<ApiClient> client_of_(const os::EpollSet::Event& ready) noexcept;

    os::EpollSet epoll_;
    std::optional<os::connect::UnixStreamListener> listener_;
    ApiChannel::Owner acts_;
    ApiTopics topics_;
    PathGate gate_;
    const os::IClock& clock_;
    BootId boot_id_;
    Clients clients_{};
    ClientKey last_key_{};
    std::optional<os::Deadline> accept_rest_{};
    infra::JsonLineOut out_{};
    infra::Tally served_{};
    infra::Tally turned_away_{};
};

}
