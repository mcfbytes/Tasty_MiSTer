// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/msx/msx_save_names.h"

#include <algorithm>

#include "infra/ascii.h"
#include "infra/path_parts.h"

namespace mister::cores::msx {

namespace {

constexpr std::size_t kPackNameChars = 39;

constexpr std::size_t kSecondCartOwner = 2;

[[nodiscard]] bool unfit_in_a_name(char c) noexcept {
    constexpr std::string_view kReserved = "/\\:*?\"<>|";
    return infra::ascii_control(c) || kReserved.contains(c);
}

}

std::string_view pack_name(std::string_view picked) noexcept {
    const std::string_view kept = infra::basename(picked).substr(0, kPackNameChars);
    return kept.substr(0, kept.rfind('.'));
}

std::string save_file_of(const SaveOwners& owners, std::size_t at, std::string_view picked) {
    const SaveOwner& owner = owners.owners[at];
    std::string_view folder;
    std::string name;
    switch (owner.kind) {
        case SaveOwnerKind::None:
            return {};
        case SaveOwnerKind::Machine:
            folder = "machine/";
            name = owner.id.empty() ? pack_name(picked) : owner.id.view();
            break;
        case SaveOwnerKind::Rom:
            folder = "rom/";
            name = owner.crc.text().c_str();
            break;
        case SaveOwnerKind::Cart:
            folder = "cart/";
            if (!owner.id.empty())
                name.append(owner.id.view()).append(at == kSecondCartOwner ? "_B" : "_A");
            break;
    }
    if (name.empty())
        return {};
    std::ranges::replace_if(name, unfit_in_a_name, '_');
    return name.insert(0, folder);
}

}
