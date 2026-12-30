// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/games_home.h"

#include <span>
#include <string>
#include <string_view>

#include "svc/card_dirs.h"
#include "svc/search_policy.h"
#include "svc/vfs.h"
#include "vfs_detail.h"

namespace mister::svc {

std::string find_games_dir(std::string_view name, const Vfs& vfs) {
    if (name.empty())
        return {};
    const std::string games = card_rel({kGamesDir, name});
    for (const SearchDir& root : search::kPrefixed) {
        const SearchPolicy one{std::span<const SearchDir>(&root, 1), true};
        for (const std::string_view rel : {name, std::string_view(games)}) {
            if (auto hit = vfs.resolve(rel, one); hit && vfs.probe().dir_exists(*hit))
                return *hit;
        }
    }
    return {};
}

std::string games_dir(std::string_view name, const Vfs& vfs) {
    if (name.empty())
        return {};
    const std::string found = find_games_dir(name, vfs);
    if (found.empty())
        return card_rel({kGamesDir, name});
    return std::string(from_root(found, vfs));
}

std::string_view from_root(std::string_view path, const Vfs& vfs) noexcept {
    const std::string_view root = vfs.root_path();
    if (!path.starts_with(root))
        return path;
    const std::string_view rest = path.substr(root.size());
    return rest.starts_with('/') ? rest.substr(1) : path;
}

std::string one_spelling(std::string_view path, const Vfs& vfs) {
    if (path.empty())
        return {};
    const std::string full = detail::compose(vfs.root_path(), path);
    std::string out;
    out.reserve(full.size());
    for (const std::string_view name : detail::folded(full).names)
        out.append(1, '/').append(name);
    return std::string(from_root(out, vfs));
}

}
