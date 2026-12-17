// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/confine_under.h"

#include <optional>
#include <vector>

#include "infra/error.h"
#include "svc/vfs.h"

namespace mister::svc {

namespace {

[[nodiscard]] std::optional<std::vector<std::string_view>> folded(std::string_view path) {
    std::vector<std::string_view> parts;
    while (!path.empty()) {
        const std::size_t cut = path.find('/');
        const std::string_view part = path.substr(0, cut);
        path = cut == std::string_view::npos ? std::string_view{} : path.substr(cut + 1);
        if (part.empty() || part == ".")
            continue;
        if (part == "..") {
            if (parts.empty())
                return std::nullopt;
            parts.pop_back();
            continue;
        }
        parts.push_back(part);
    }
    return parts;
}

[[nodiscard]] bool inside(std::string_view root, std::string_view real) noexcept {
    if (real == root)
        return true;
    if (root == "/")
        return real.starts_with('/');
    return real.size() > root.size() && real.starts_with(root) && real[root.size()] == '/';
}

}

Ex<std::string> ConfineRoot::confine(const Vfs& vfs, std::string_view guest) const {
    const std::string_view root = path;

    if (root.empty())
        return std::unexpected(infra::refused(Errc::not_found));
    if (guest.empty() || guest.front() == '/')
        return std::unexpected(infra::refused(Errc::not_found));
    if (guest.find('\0') != std::string_view::npos)
        return std::unexpected(infra::refused(Errc::not_found));
    const auto parts = folded(guest);
    if (!parts)
        return std::unexpected(infra::refused(Errc::not_found));

    const auto real_root = vfs.probe().canonical(root);
    if (!real_root)
        return std::unexpected(infra::refused(Errc::not_found));

    std::string host(root);
    std::string parent(root);
    for (const std::string_view part : *parts) {
        parent = host;
        if (host.empty() || host.back() != '/')
            host.push_back('/');
        host.append(part);
    }

    if (const auto real = vfs.probe().canonical(host)) {
        if (!inside(*real_root, *real))
            return std::unexpected(infra::refused(Errc::not_found));
        return host;
    }

    if (vfs.probe().name_kind(host) != StorageProbe::NameKind::Absent)
        return std::unexpected(infra::refused(Errc::not_found));
    const auto dir = vfs.probe().canonical(parent);
    if (!dir || !inside(*real_root, *dir))
        return std::unexpected(infra::refused(Errc::not_found));
    return host;
}

}
