// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/filter_files.h"

#include <cstddef>
#include <string>
#include <vector>

#include "infra/ascii.h"
#include "svc/card_dirs.h"
#include "svc/dir_entry.h"
#include "svc/scan_filter.h"
#include "svc/vfs.h"

namespace mister::svc {

std::string FilterFiles::step(const Vfs& vfs, std::string_view current, FileStep to) const {
    const std::string_view base = dir;
    std::string full{base};
    full.push_back('/');
    full.append(current);

    const bool have_current = !current.empty() && vfs.probe().file_exists(full);
    const std::string listed = have_current ? full.substr(0, full.rfind('/')) : std::string{base};

    const auto listing = vfs.scan(
        listed,
        ScanFilter{
            .extensions = "TXT",
            .directories = false,
            .files = true,
            .zip_as_directory = false
        }
    );
    if (!listing || listing->empty())
        return {};
    const std::vector<DirEntry>& entries = *listing;

    std::size_t pick = 0;
    if (have_current) {
        const std::string_view leaf = std::string_view{full}.substr(listed.size() + 1);

        std::size_t idx = 0;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].name == leaf) {
                idx = i;
                break;
            }
            if (infra::ieq(entries[i].name, leaf))
                idx = i;
        }
        const std::size_t last = entries.size() - 1;
        if (to == FileStep::Next) {
            pick = idx == last ? 0 : idx + 1;
        } else {
            pick = idx == 0 ? last : idx - 1;
        }
    }

    std::string out = listed + "/" + entries[pick].name;
    out.erase(0, base.size() + 1);
    return out;
}

std::string FilterFiles::picker_start(const Vfs& vfs, std::string_view current) const {
    if (current.empty())
        return std::string{dir};
    std::string path = card_rel({dir, current});
    if (!vfs.probe().file_exists(path))
        return std::string{dir};
    return path;
}

std::string_view FilterFiles::strip(std::string_view picked) const noexcept {
    std::string needle{dir};
    needle.push_back('/');
    const auto at = infra::ifind(picked, needle);
    if (!at)
        return picked;
    std::string_view rest = at->tail_of(picked).substr(needle.size());
    while (!rest.empty() && rest.front() == '/')
        rest.remove_prefix(1);
    return rest;
}

}
