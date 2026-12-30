// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "svc/asset_name.h"

namespace mister::svc::detail {

inline std::string compose(std::string_view root, std::string_view path) {
    if (!path.empty() && path.front() == '/')
        return std::string(path);
    std::string out(root);
    while (out.size() > 1 && out.back() == '/')
        out.pop_back();
    out.push_back('/');
    out.append(path);
    return out;
}

struct FoldedPath {
    std::vector<std::string_view> names;
    bool climbs_out = false;
};

inline FoldedPath folded(std::string_view path) {
    FoldedPath out;
    while (!path.empty()) {
        const std::size_t cut = path.find('/');
        const std::string_view name = path.substr(0, cut);
        path = cut == std::string_view::npos ? std::string_view{} : path.substr(cut + 1);
        if (name.empty() || name == ".")
            continue;
        if (name != "..") {
            out.names.push_back(name);
        } else if (out.names.empty()) {
            out.climbs_out = true;
        } else {
            out.names.pop_back();
        }
    }
    return out;
}

inline bool has_nested_zip(std::string_view path) noexcept {
    const asset_name::ZipSplit s = asset_name::zip_split(path);
    if (!s.zipped)
        return false;
    return infra::ifind(path.substr(s.archive.size()), ".zip").has_value();
}

constexpr std::optional<std::string_view> relative_member(
    std::string_view folder,
    std::string_view path
) noexcept {
    if (folder.empty())
        return path;
    if (!infra::istarts_with(path, folder))
        return std::nullopt;
    const std::string_view sub = path.substr(folder.size());
    if (!sub.empty() && sub.front() == '/')
        return sub.substr(1);
    return std::nullopt;
}

constexpr bool in_same_folder(std::string_view folder, std::string_view path) noexcept {
    const std::string_view dir = infra::dir_or_empty(path);
    return folder.size() == dir.size()
        && infra::icompare_n(dir, folder, infra::ByteCount{dir.size()}) == 0;
}

}
