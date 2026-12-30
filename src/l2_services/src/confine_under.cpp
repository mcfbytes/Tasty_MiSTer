// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/confine_under.h"

#include <string>
#include <string_view>

#include "infra/error.h"
#include "svc/vfs.h"
#include "vfs_detail.h"

namespace mister::svc {

namespace {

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
    const detail::FoldedPath parts = detail::folded(guest);
    if (parts.climbs_out)
        return std::unexpected(infra::refused(Errc::not_found));

    const auto real_root = vfs.probe().canonical(root);
    if (!real_root)
        return std::unexpected(infra::refused(Errc::not_found));

    std::string host(root);
    std::string parent(root);
    for (const std::string_view part : parts.names) {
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
