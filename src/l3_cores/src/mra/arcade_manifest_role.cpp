// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mra/arcade_manifest_role.h"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cores/mra/arcade_facts.h"
#include "cores/mra/mra_cheat_records.h"
#include "cores/mra/mra_doc.h"
#include "cores/mra/mra_stager.h"

namespace mister::cores::mra {

std::uint64_t ArcadeManifestRole::doc_max() const noexcept {
    return mra::kMraDocMax;
}

std::string_view ArcadeManifestRole::root_of(std::string_view manifest_rel) const noexcept {
    return mra::arcade_root_of(manifest_rel);
}

ManifestDocFacts ArcadeManifestRole::facts_of(std::string_view doc) const {
    mra::MraDoc parsed;
    parsed.parse(doc);
    return ManifestDocFacts{
        .vertical = parsed.vertical,
        .rotation = parsed.rotation,
        .setname = std::move(parsed.setname),
        .setname_same_dir = parsed.setname_same_dir,
        .buttons_names = std::move(parsed.buttons_names),
        .buttons_default = std::move(parsed.buttons_default)
    };
}

ManifestDocFacts ArcadeManifestRole::facts_at(
    std::string_view text,
    std::string_view path,
    const svc::Vfs& vfs
) const {

    const auto doc = manifest_document(text, path, vfs);
    if (!doc || doc->empty())
        return {};
    return facts_of(*doc);
}

std::unique_ptr<ICheatRecords> ArcadeManifestRole::cheats_of(std::string_view doc) const {
    mra::MraDoc parsed;
    if (!doc.empty())
        parsed.parse(doc);
    return std::make_unique<mra::MraCheatRecords>(std::move(parsed.cheats), parsed.cheat_geometry);
}

std::unique_ptr<IManifestStager> ArcadeManifestRole::stager_of(
    std::string_view doc,
    std::string_view manifest_rel,
    const svc::Vfs& vfs
) const {
    return mra::MraStager::of(doc, manifest_rel, vfs);
}

proto::FileSize ArcadeManifestRole::archive_bytes(
    std::string_view manifest_rel,
    const svc::Vfs& vfs
) const {
    const auto parsed = read_arcade_document({}, manifest_rel, vfs);
    if (!parsed)
        return proto::FileSize{};
    const std::string_view root = mra::mame_root_of(vfs, manifest_rel);
    std::vector<std::string> seen;
    proto::FileSize total{};
    for (const mra::Rom& rom : parsed->roms) {
        std::string_view zips = rom.zips;
        while (!zips.empty()) {
            const std::size_t bar = zips.find('|');
            const std::string_view zip = zips.substr(0, bar);
            zips = bar == std::string_view::npos ? std::string_view{} : zips.substr(bar + 1);
            if (zip.empty())
                continue;
            std::string path(root);
            path.append(mra::zip_prefix(zip));
            path.append(zip);
            if (std::ranges::find(seen, path) != seen.end())
                continue;
            auto f = vfs.open(path, svc::OpenMode::Read);
            const auto size = f ? (*f)->size() : Ex<proto::FileSize>{std::unexpected(f.error())};
            if (size)
                total = total.advance(*size);
            seen.push_back(std::move(path));
        }
    }
    return total;
}

constinit const ArcadeManifestRole kMraRole{};

}
