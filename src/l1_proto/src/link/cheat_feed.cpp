// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/cheat_feed.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "infra/prelude.h"
#include "proto/types.h"

namespace mister::proto::link {

namespace {

constexpr auto kEmptyCheatSet = std::to_array<std::uint8_t>({0, 0});
constexpr IoIndex kCheatIndex{255};

}

Ex<void> CheatFeed::open(hal::ISpiTransport& link, std::span<const std::uint8_t> table) {

    if (held())
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    rest_ = {};

    const std::span<const std::uint8_t> payload = table.empty()
        ? std::span<const std::uint8_t>{kEmptyCheatSet}
        : table;
    if (payload.size() > held_bytes_.size())
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    auto ds = DownloadSession::begin(link, kCheatIndex);
    if (!ds)
        return std::unexpected(ds.error());

    const auto taken = ds->write_taken(payload);
    if (!taken)
        return std::unexpected(taken.error());
    if (link.posted()) {
        const auto left = payload.subspan(*taken);
        for (std::size_t i = 0; i < left.size(); ++i)
            held_bytes_[i] = left[i];
        rest_ = std::span<const std::uint8_t>{held_bytes_}.first(left.size());
        ds_.emplace(std::move(*ds));
        return {};
    }

    if (auto end = ds->end_or_post(); !end)
        return std::unexpected(end.error());
    return {};
}

Ex<bool> CheatFeed::resume() {
    if (!ds_)
        return true;
    if (ds_->link_posted())
        return false;
    if (!rest_.empty()) {
        const auto taken = ds_->write_taken(rest_);
        if (!taken) {
            ds_.reset();
            rest_ = {};
            return std::unexpected(taken.error());
        }
        if (ds_->link_posted()) {

            rest_ = rest_.subspan(*taken);
            return false;
        }
    }
    const auto end = ds_->end_or_post();
    ds_.reset();
    rest_ = {};
    if (!end)
        return std::unexpected(end.error());
    return true;
}

void CheatFeed::abandon() noexcept {
    if (ds_)
        ds_->abandon();
    ds_.reset();
    rest_ = {};
}

}
