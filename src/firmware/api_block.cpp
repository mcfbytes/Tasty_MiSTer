// SPDX-License-Identifier: GPL-3.0-or-later
#include "api_block.h"

#include <array>
#include <cerrno>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "infra/errno.h"
#include "infra/file_mode.h"
#include "infra/hex_text.h"
#include "infra/path_parts.h"
#include "os/connect/unix_stream_listener.h"
#include "os/epoll_set.h"
#include "os/file_create.h"
#include "report.h"
#include "svc/entropy.h"

namespace mister::fw {
namespace {

constexpr infra::FileMode kSocketMode{0660};
constexpr infra::FileMode kSocketDirMode{0700};

[[nodiscard]] Ex<app::api::BootId> draw_boot_id() noexcept {
    std::array<std::uint8_t, 8> drawn{};
    if (const Ex<void> r = svc::read_entropy(drawn); !r)
        return std::unexpected(r.error());
    app::api::BootId id{};
    for (const std::uint8_t byte : drawn)
        (void)id.append(infra::HexText::zero_padded(byte).c_str());
    return id;
}

[[nodiscard]] bool no_place_for(std::string_view socket) {
    const std::optional<std::string_view> dir = infra::nested_dir(socket);
    const std::optional<std::string_view> place = dir ? infra::nested_dir(*dir) : std::nullopt;
    if (!place)
        return false;
    const auto found = os::open_existing(
        std::string{*place}.c_str(),
        os::OpenFlags::read_only().directory()
    );
    return !found && found.error() == infra::Errno{ENOENT};
}

[[nodiscard]] Ex<os::connect::UnixStreamListener> listen_at(std::string_view path) {

    (void)os::make_dir(std::string{infra::dir_or_empty(path)}.c_str(), kSocketDirMode);
    return os::connect::UnixStreamListener::open(path, kSocketMode);
}

}

void ApiBlock::open() noexcept {
    if (no_place_for(w_.paths.socket)) {
        return report(
            "control API: no /run on this system (the session continues without it): open",
            Error{Errc::not_found, ERR_SITE(), 0}
        );
    }
    auto epoll = os::EpollSet::create();
    if (!epoll)
        return w_.verdict.refuse("T-API: EpollSet::create", epoll.error());
    auto fds = xthread::ParkFds::create(w_.api_wake);
    if (!fds)
        return w_.verdict.refuse("T-API: ParkFds::create", fds.error());
    const auto boot_id = draw_boot_id();
    if (!boot_id)
        return w_.verdict.refuse("T-API: read_entropy", boot_id.error());
    auto listener = listen_at(w_.paths.socket);
    if (!listener)
        return w_.verdict.refuse("T-API: UnixStreamListener::open", listener.error());
    if (auto added = epoll->add(listener->fd().get()); !added)
        return w_.verdict.refuse("T-API: EpollSet::add", added.error());
    fds_.emplace(std::move(*fds));
    host_.emplace(
        std::move(*epoll),
        std::move(*listener),
        app::api::ApiHost::Wiring{
            .channel = w_.wires.channel_,
            .topics =
                {.session = w_.wires.session_,
                 .slots = w_.slots,
                 .menu = w_.menu,
                 .timing = w_.timing,
                 .stats = w_.stats,
                 .notices = w_.wires.notices_},
            .vfs = w_.vfs,
            .clock = w_.clock,
            .boot_id = *boot_id
        }
    );
}

std::optional<app::api::ApiMain> ApiBlock::make_main(const MainCx&) noexcept {
    if (!host_ || !fds_)
        return std::nullopt;
    return std::optional<app::api::ApiMain>{std::in_place, *host_, std::move(*fds_)};
}

}
