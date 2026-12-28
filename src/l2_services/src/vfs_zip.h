// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "browse_rules.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "svc/archive.h"
#include "svc/file.h"
#include "svc/types.h"

namespace mister::svc::detail {

struct ZipListing {
    std::vector<ZipMember> members;
};

[[nodiscard]] Ex<ZipListing> zip_list(const std::string& archive);
[[nodiscard]] Ex<std::unique_ptr<IFile>> zip_open_member(
    const std::string& archive,
    const std::string& member
);
[[nodiscard]] Ex<std::unique_ptr<IFile>> zip_open_member_by_crc(
    const std::string& archive,
    Crc32 crc
);

class ZipMembers {
public:
    ZipMembers();
    ~ZipMembers();
    ZipMembers(const ZipMembers&) = delete;
    ZipMembers& operator=(const ZipMembers&) = delete;

    [[nodiscard]] bool has(const std::string& archive, const std::string& member);

private:
    struct Open;
    std::unique_ptr<Open> open_;
};

[[nodiscard]] bool zip_has_folder(const std::string& archive, std::string member);

[[nodiscard]] bool zip_archive_opens(const std::string& archive);

[[nodiscard]] Ex<std::unique_ptr<IArchive>> zip_make_archive(
    const std::string& archive,
    std::size_t max
);

}
