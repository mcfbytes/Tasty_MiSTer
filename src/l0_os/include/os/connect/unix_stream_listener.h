// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/error.h"
#include "infra/file_mode.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"
#include "os/connect/unix_stream_socket.h"
#include "os/connect/user_id.h"

namespace mister::os::connect {

class UnixStreamListener {
    TASTY_SEAT_EXEMPT(component);

public:
    struct Peer {
        UnixStreamSocket socket;
        UserId user{};
    };

    [[nodiscard]] static Ex<UnixStreamListener> open(
        std::string_view path,
        infra::FileMode mode
    ) noexcept;

    UnixStreamListener(UnixStreamListener&&) noexcept = default;
    UnixStreamListener& operator=(UnixStreamListener&&) = delete;
    UnixStreamListener(const UnixStreamListener&) = delete;
    UnixStreamListener& operator=(const UnixStreamListener&) = delete;
    ~UnixStreamListener();

    [[nodiscard]] Ex<std::optional<Peer>> accept() noexcept;

    [[nodiscard]] const UniqueFd& fd() const noexcept { return fd_; }

    [[nodiscard]] std::string_view path() const noexcept { return path_.view(); }

private:
    UnixStreamListener(UniqueFd fd, const infra::PathText& path) noexcept;

    UniqueFd fd_;
    infra::PathText path_{};
};

}
