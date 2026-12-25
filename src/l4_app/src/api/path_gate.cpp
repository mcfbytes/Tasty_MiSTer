// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/api/path_gate.h"

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <string>

#include "infra/ascii.h"
#include "svc/asset_name.h"
#include "svc/card_dirs.h"

namespace mister::app::api {
namespace {

struct PathPart {
    std::string_view name;

    [[nodiscard]] bool in(std::string_view path) const noexcept {
        return std::ranges::any_of(path | std::views::split('/'), [this](const auto& piece) {
            return infra::ieq(std::string_view{piece.begin(), piece.end()}, name);
        });
    }
};

constexpr PathPart kParent{".."};
constexpr PathPart kGames{svc::kGamesDir};

struct Root {
    std::string_view dir;

    [[nodiscard]] std::string_view beneath(std::string_view path) const noexcept {
        std::string_view root = dir;
        while (root.ends_with('/'))
            root.remove_suffix(1);
        if (!path.starts_with(root))
            return {};
        path.remove_prefix(root.size());
        if (!path.starts_with('/'))
            return {};
        while (path.starts_with('/'))
            path.remove_prefix(1);
        return path;
    }
};

constexpr auto kRoots = std::to_array<Root>({
    {svc::kSdRoot},
    {"/media/usb0"},
    {"/media/usb1"},
    {"/media/usb2"},
    {"/media/usb3"},
    {"/media/usb4"},
    {"/media/usb5"},
    {"/media/network"},
});

[[nodiscard]] bool spelled_inside(Root storage, std::string_view path) noexcept {
    if (!path.starts_with('/') || !storage.beneath(path).empty())
        return true;
    return std::ranges::any_of(kRoots, [path](Root root) { return !root.beneath(path).empty(); });
}

[[nodiscard]] std::optional<std::string> real_path(const svc::Vfs& vfs, std::string_view path) {
    if (const Ex<std::string> real = vfs.probe().canonical(path))
        return *real;
    const svc::asset_name::ZipSplit zip = svc::asset_name::zip_split(path);
    if (!zip.zipped || zip.member.empty())
        return std::nullopt;
    const Ex<std::string> archive = vfs.probe().canonical(zip.archive);
    if (!archive)
        return std::nullopt;
    return *archive;
}

}

Ex<infra::PathText> PathGate::admit(std::string_view path, Under under) const {
    const auto refused = [] {
        return std::unexpected(infra::refused(Errc::not_found));
    };
    const Root storage{vfs_.root_path()};
    if (path.empty() || kParent.in(path) || !spelled_inside(storage, path))
        return refused();
    const std::optional<std::string> real = real_path(vfs_, path);
    if (!real)
        return refused();

    std::string_view inside{};
    const auto look_under = [this, &inside, &real](Root root) {
        if (!inside.empty())
            return;

        const Ex<std::string> at = vfs_.probe().canonical(root.dir);
        if (at)
            inside = Root{*at}.beneath(*real);
    };
    look_under(storage);
    for (const Root root : kRoots)
        look_under(root);
    if (inside.empty())
        return refused();
    if (under == Under::GamesFolder) {
        const std::size_t name = inside.rfind('/');
        if (name == std::string_view::npos || !kGames.in(inside.substr(0, name)))
            return refused();
    }

    infra::PathText out{};
    const std::string_view on_storage = storage.beneath(path);
    if (!out.assign(on_storage.empty() ? path : on_storage))
        return refused();
    return out;
}

bool PathGate::names_a_core(std::string_view core) noexcept {
    return !core.empty() && !core.starts_with('/') && !kParent.in(core);
}

}
