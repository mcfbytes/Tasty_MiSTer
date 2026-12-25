// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "app/api/api_method.h"
#include "app/api/api_request.h"
#include "app/api/api_slot.h"
#include "app/api/api_topics.h"
#include "app/api/notice_seq.h"
#include "infra/byte_count.h"
#include "infra/json_in.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/unique_fd.h"
#include "os/connect/unix_stream_socket.h"
#include "os/connect/user_id.h"
#include "os/deadline.h"
#include "os/epoll_set.h"

namespace mister::app::api {

enum class ApiTier : std::uint8_t { Play, Input };

[[nodiscard]] constexpr ApiTier tier_of(os::connect::UserId user) noexcept {
    return user.is_root() ? ApiTier::Input : ApiTier::Play;
}

[[nodiscard]] constexpr std::string_view name(ApiTier tier) noexcept {
    return tier == ApiTier::Input ? "input" : "play";
}

class ApiClient {
    TASTY_SEAT_RESIDENT(Api);

public:
    using Instant = os::RawMonotonicClock::time_point;

    static constexpr infra::ByteCount kInBytes = infra::kJsonMaxLine + infra::ByteCount{1};

    static constexpr infra::ByteCount kLineRoom = infra::kJsonMaxServerLine + infra::ByteCount{1};
    static constexpr infra::ByteCount kAnswerRoom{2048};
    static constexpr std::size_t kMaxActs = 2;
    static constexpr infra::ByteCount kOutBytes = kLineRoom + kLineRoom + kAnswerRoom * kMaxActs;
    static constexpr infra::Tally kLinesPerSecond{100};
    static constexpr std::chrono::seconds kUnreadLimit{10};

    static constexpr std::chrono::seconds kGreetLimit{10};

    ApiClient(
        os::connect::UnixStreamSocket socket,
        ClientKey key,
        ApiTier tier,
        Instant now
    ) noexcept
        : socket_(std::move(socket)),
          key_(key),
          tier_(tier),
          greet_by_(os::Deadline::at_point(now + kGreetLimit)) {}

    ApiClient(const ApiClient&) = delete;
    ApiClient& operator=(const ApiClient&) = delete;

    [[nodiscard]] const infra::UniqueFd& fd() const noexcept { return socket_.fd(); }

    [[nodiscard]] ClientKey key() const noexcept { return key_; }

    [[nodiscard]] ApiTier tier() const noexcept { return tier_; }

    void read() noexcept;

    [[nodiscard]] std::optional<std::string_view> line() const noexcept;
    void drop_line() noexcept;

    [[nodiscard]] bool line_too_long() const noexcept;

    [[nodiscard]] bool has_room() const noexcept {
        return kOutBytes - pending_out_() >= kLineRoom + kAnswerRoom * kMaxActs;
    }

    void send(std::string_view line) noexcept;

    void flush(Instant now) noexcept;

    [[nodiscard]] bool has_credit(Instant now) noexcept;

    void take_credit() noexcept { lines_.add(); }

    [[nodiscard]] bool may_act() const noexcept { return acts_ < kMaxActs; }

    void act_sent() noexcept { ++acts_; }

    void act_ended() noexcept { --acts_; }

    [[nodiscard]] bool greeting_overdue(Instant now) const noexcept {
        return greeting == Greeting::Awaited && greet_by_.expired_at(now);
    }

    void hang_up() noexcept { broken_ = true; }

    void close_after_flush() noexcept { closing_ = true; }

    [[nodiscard]] bool reading() const noexcept { return !broken_ && !closing_; }

    [[nodiscard]] bool finished() const noexcept {
        const bool flushed = pending_out_().empty();
        return broken_ || (closing_ && flushed) || (ended_ && flushed && acts_ == 0 && !line());
    }

    [[nodiscard]] std::optional<os::EpollSet::Interest> new_interest() noexcept;

    [[nodiscard]] bool wants_tick() const noexcept {
        TASTY_SEAT_BODY(ApiClient);
        return !pending_out_().empty()
            || line().has_value()
            || line_too_long()
            || !topics.is_empty()
            || greeting == Greeting::Awaited;
    }

    Greeting greeting = Greeting::Awaited;
    ApiTopicSet topics{};
    ApiTopicSet dirty{};
    NoticeSeq told{};

private:
    [[nodiscard]] infra::ByteCount pending_out_() const noexcept { return out_held_ - out_sent_; }

    [[nodiscard]] std::span<const char> owed_() const noexcept {
        return out_sent_.past_in(out_held_.first_in(std::span<const char>{out_}));
    }

    os::connect::UnixStreamSocket socket_;
    ClientKey key_;
    ApiTier tier_;
    os::Deadline greet_by_;
    bool ended_ = false;
    bool broken_ = false;
    bool closing_ = false;
    os::EpollSet::Interest asked_ = os::EpollSet::Interest::Read;
    std::size_t acts_ = 0;
    infra::Tally lines_{};
    std::optional<Instant> second_{};
    std::optional<os::Deadline> unread_{};
    infra::ByteCount in_held_{};
    infra::ByteCount out_held_{};
    infra::ByteCount out_sent_{};
    std::array<char, kInBytes.size()> in_{};
    std::array<char, kOutBytes.size()> out_{};
};

}
