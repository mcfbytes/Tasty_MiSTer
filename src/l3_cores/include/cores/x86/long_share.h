// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "cores/host_file_sandbox.h"
#include "cores/x86/dos_cursor.h"
#include "cores/x86/dos_entry.h"
#include "cores/x86/dos_folder_names.h"
#include "cores/x86/dos_open_files.h"
#include "cores/x86/long_path.h"
#include "cores/x86/long_share_reply.h"
#include "cores/x86/long_share_request.h"
#include "cores/x86/share_path.h"
#include "cores/x86/x86_share_key.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/file_facts.h"
#include "svc/move_names.h"

namespace mister::cores::x86 {

class LongShare {
    TASTY_SEAT_RESIDENT(Io);

public:
    using Request = LongShareRequest;
    using Reply = LongShareReply;

    [[nodiscard]] Reply serve(
        const Request& asked,
        HostFileSandbox& share,
        DosOpenFiles& files,
        DosFolderNames& names
    );

    void reset() noexcept;

private:
    struct Place {
        SharePath folder{};
        SharePath path{};
        std::optional<svc::FileFacts> facts{};
    };

    struct Search {
        ShareFindKey key{};
        SharePath folder{};
        std::vector<DosEntry> entries{};
        Request::Wanted wanted{};
        DosCursor next{};
    };

    static constexpr std::size_t kMostSearches = 128;

    [[nodiscard]] std::optional<Place> find_path_(
        const HostFileSandbox& share,
        DosFolderNames& names,
        const LongPath& path,
        LastName last
    ) const;

    [[nodiscard]] Reply info_();
    [[nodiscard]] Reply rmdir_(
        const Request& asked,
        HostFileSandbox& share,
        DosFolderNames& names
    ) const;
    [[nodiscard]] Reply mkdir_(
        const Request& asked,
        HostFileSandbox& share,
        DosFolderNames& names
    ) const;
    [[nodiscard]] Reply chdir_(
        const Request& asked,
        const HostFileSandbox& share,
        DosFolderNames& names
    ) const;
    [[nodiscard]] Reply set_size_(const Request& asked, DosOpenFiles& files) const;
    [[nodiscard]] Reply set_time_(
        const Request& asked,
        HostFileSandbox& share,
        DosFolderNames& names
    ) const;
    [[nodiscard]] Reply get_attr_(
        const Request& asked,
        const HostFileSandbox& share,
        DosFolderNames& names
    ) const;
    [[nodiscard]] Reply rename_(
        const Request& asked,
        HostFileSandbox& share,
        DosFolderNames& names
    ) const;

    [[nodiscard]] Reply respell_(const svc::MoveNames& names, HostFileSandbox& share) const;
    [[nodiscard]] Reply delete_(
        const Request& asked,
        HostFileSandbox& share,
        DosFolderNames& names
    ) const;
    [[nodiscard]] Reply handle_info_(const Request& asked, DosOpenFiles& files) const;
    [[nodiscard]] Reply handle_time_(const Request& asked, DosOpenFiles& files) const;
    [[nodiscard]] Reply find_first_(
        const Request& asked,
        const HostFileSandbox& share,
        DosFolderNames& names
    );
    [[nodiscard]] Reply find_next_(const Request& asked, const HostFileSandbox& share);
    [[nodiscard]] Reply find_close_(const Request& asked);
    [[nodiscard]] Reply names_of_(
        const Request& asked,
        const HostFileSandbox& share,
        DosFolderNames& names
    ) const;
    [[nodiscard]] Reply open_(
        const Request& asked,
        HostFileSandbox& share,
        DosOpenFiles& files,
        DosFolderNames& names
    ) const;

    [[nodiscard]] ShareFindKey take_find_key_();

    [[nodiscard]] std::optional<Reply> next_found_(
        const HostFileSandbox& share,
        Search& search
    ) const;

    std::vector<Search> searches_{};
    ShareFindKey last_key_{};
};

}
