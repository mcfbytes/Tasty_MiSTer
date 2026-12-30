// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>
#include <string_view>

#include "app/mount_ask.h"
#include "app/mount_queue.h"
#include "app/owner_io.h"
#include "app/path_text.h"
#include "app/remembered_path.h"
#include "cores/core_folders.h"
#include "cores/save_owners.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class SaveOwnerMounts {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Wiring {
        const svc::Vfs& vfs;
        const cores::SaveOwnersCell& owners;
    };

    explicit SaveOwnerMounts(const Wiring& w) noexcept : vfs_(w.vfs), owners_(w.owners) {}

    struct Facts {
        cores::FolderName folder;
        const RememberedStem& stem;
        const cores::SaveOwnersRow& row;
        proto::CompanionBindGen gen{};
        bool idle = false;
    };

    struct Image {
        std::optional<proto::SlotIndex> slot{};
        PathText path{};
        bool cleared = false;
        bool asked = false;
    };

    using Images = std::array<Image, cores::SaveOwners::kCount>;

    [[nodiscard]] std::optional<MountAsk> step(
        const Facts& facts,
        const MountQueue& mounts,
        OwnerIo& io
    );

    void begin_session() noexcept;

    void drop() noexcept;

    [[nodiscard]] bool owes() const noexcept { return plan_.has_value(); }

    struct Naming {
        std::string_view folder{};
        std::string_view picked{};
    };

    [[nodiscard]] static Images images_of(
        const cores::SaveOwners& owners,
        const cores::SaveOwnersRow& row,
        const Naming& names
    );

private:
    struct Plan {
        cores::SaveOwnersGen gen{};
        Images images{};
    };

    void take_(const cores::SaveOwners& owners, const Facts& facts);

    const svc::Vfs& vfs_;
    const cores::SaveOwnersCell& owners_;
    cores::SaveOwnersCell::Reader reader_{};
    std::optional<cores::SaveOwnersGen> taken_{};
    std::optional<Plan> plan_{};
};

}
