// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cores/host_file_sandbox.h"
#include "cores/x86/dos_entry.h"
#include "cores/x86/dos_name83.h"
#include "cores/x86/share_path.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/file_facts.h"

namespace mister::cores::x86 {

class DosFolderNames {
    TASTY_SEAT_RESIDENT(Io);

public:
    enum class NameSet : std::uint8_t { Dos, Long };

    struct Child {
        SharePath path{};
        std::optional<svc::FileFacts> facts{};
    };

    [[nodiscard]] Ex<std::vector<DosEntry>> view(
        const HostFileSandbox& share,
        const SharePath& folder
    );

    [[nodiscard]] std::optional<DosEntry> entry_named(
        const HostFileSandbox& share,
        const SharePath& folder,
        std::string_view name,
        NameSet spelled
    );

    [[nodiscard]] std::optional<Child> child_named(
        const HostFileSandbox& share,
        const SharePath& folder,
        std::string_view name,
        NameSet spelled
    );

    void clear() noexcept;

private:
    using Aliases = std::map<std::string, Name83, std::less<>>;

    struct Folder {
        std::string key{};
        Aliases aliases{};
    };

    static constexpr std::size_t kMostFolders = 256;

    [[nodiscard]] Child child_at_(const HostFileSandbox& share, SharePath path) const;
    [[nodiscard]] Aliases take_(const std::string& key);
    void keep_(Folder folder);

    std::vector<Folder> folders_{};
};

}
