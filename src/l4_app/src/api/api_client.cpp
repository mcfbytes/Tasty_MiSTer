// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/api/api_client.h"

#include <algorithm>
#include <cstddef>
#include <span>

namespace mister::app::api {

void ApiClient::read() noexcept {
    TASTY_SEAT_BODY(ApiClient);
    const std::span<char> room = in_held_.past_in(std::span<char>{in_});
    if (room.empty() || ended_)
        return;
    const auto got = socket_.read_some(std::as_writable_bytes(room));
    if (!got) {
        broken_ = true;
    } else if (*got) {
        ended_ = (*got)->empty();
        in_held_ += infra::ByteCount{(*got)->size()};
    }
}

std::optional<std::string_view> ApiClient::line() const noexcept {
    const std::span<const char> bytes = in_held_.first_in(std::span<const char>{in_});
    const std::string_view held{bytes.data(), bytes.size()};
    const std::size_t end = held.find('\n');
    if (end == std::string_view::npos)
        return std::nullopt;
    return held.substr(0, end);
}

void ApiClient::drop_line() noexcept {
    const std::optional<std::string_view> done = line();
    if (!done)
        return;
    const std::span<char> held = in_held_.first_in(std::span<char>{in_});
    const std::span<char> rest = held.subspan(done->size() + 1);
    std::ranges::copy(rest, held.begin());
    in_held_ = infra::ByteCount{rest.size()};
}

bool ApiClient::line_too_long() const noexcept {
    return in_held_ == kInBytes && !line();
}

void ApiClient::send(std::string_view text) noexcept {
    if (broken_)
        return;
    const infra::ByteCount size{text.size()};
    if (size.empty() || size > kOutBytes - pending_out_()) {
        broken_ = true;
        return;
    }
    if (size > kOutBytes - out_held_) {
        std::ranges::copy(owed_(), out_.begin());
        out_held_ = pending_out_();
        out_sent_ = {};
    }
    std::ranges::copy(text, out_held_.past_in(std::span<char>{out_}).begin());
    out_held_ += size;
}

void ApiClient::flush(Instant now) noexcept {
    TASTY_SEAT_BODY(ApiClient);
    bool moved = false;
    while (!broken_ && !pending_out_().empty()) {
        const auto taken = socket_.write_some(std::as_bytes(owed_()));
        if (!taken) {
            broken_ = true;
            return;
        }
        if (taken->empty())
            break;
        out_sent_ += infra::ByteCount{taken->size()};
        moved = true;
    }
    if (pending_out_().empty()) {
        out_held_ = {};
        out_sent_ = {};
        unread_.reset();
    } else if (moved || !unread_) {
        unread_ = os::Deadline::at_point(now + kUnreadLimit);
    } else if (unread_->expired_at(now)) {
        broken_ = true;
    }
}

bool ApiClient::has_credit(Instant now) noexcept {
    if (!second_ || now - *second_ >= std::chrono::seconds{1}) {
        second_ = now;
        lines_ = {};
    }
    return lines_ != kLinesPerSecond;
}

std::optional<os::EpollSet::Interest> ApiClient::new_interest() noexcept {
    using Interest = os::EpollSet::Interest;

    const bool in = reading() && !ended_ && !line() && !line_too_long();
    const bool out = !pending_out_().empty();
    const Interest want = in ? (out ? Interest::ReadWrite : Interest::Read)
                             : (out ? Interest::Write : Interest::None);
    if (want == asked_)
        return std::nullopt;
    asked_ = want;
    return want;
}

}
