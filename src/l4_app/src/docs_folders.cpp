// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/docs_folders.h"

#include <array>
#include <span>

#include "app/browse_source.h"
#include "infra/path_parts.h"
#include "svc/games_home.h"
#include "svc/search_policy.h"
#include "svc/vfs.h"

namespace mister::app {
namespace {

constexpr std::string_view kManualsDir = "Manuals";
constexpr std::array<std::string_view, 3> kManualExtensions{".md", ".txt", ".pdf"};

std::string manuals_of(const IBrowseSource& storage, std::string_view name) {
    std::string dir = docs_dir_of(storage, name);
    if (dir.empty())
        dir = docs_of(name);
    return dir + "/" + std::string{kManualsDir};
}

}

std::string docs_of(std::string_view core) {
    return "docs/" + std::string{core};
}

std::string docs_dir_of(const IBrowseSource& storage, std::string_view core) {
    const std::string rel = docs_of(core);
    for (const svc::SearchDir& root : svc::search::kPrefixed) {
        const svc::SearchPolicy one{std::span<const svc::SearchDir>(&root, 1), true};
        if (auto hit = storage.resolve(rel, one); hit && storage.dir_exists(*hit))
            return *hit;
    }
    return {};
}

std::optional<std::string> game_manual_of(
    const IBrowseSource& storage,
    const svc::Vfs& files,
    const ManualAsk& game
) {
    if (game.core.empty() || infra::stem(game.path).empty())
        return std::nullopt;
    const std::string dir = manuals_of(storage, game.core);
    const std::string cd_dir = game.cd_core.empty() ? std::string{}
                                                    : manuals_of(storage, game.cd_core);
    for (const std::string_view ext : kManualExtensions) {
        svc::Vfs::AssetQuery q{};
        q.rom_path = game.path;
        q.crc = game.crc;
        q.ext = ext;
        q.core_dir = dir;

        q.beside_rom = ext == ".pdf";
        if (q.beside_rom)
            q.cd_asset_dir = cd_dir;
        q.serial = game.serial;
        if (auto hit = files.find_game_asset(q))
            return std::string{svc::from_root(*hit, files)};
    }
    return std::nullopt;
}

}
