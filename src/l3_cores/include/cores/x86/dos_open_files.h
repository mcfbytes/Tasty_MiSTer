// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <map>
#include <memory>

#include "cores/x86/dos_open_mode.h"
#include "cores/x86/x86_share_key.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/file.h"

namespace mister::cores::x86 {

class DosOpenFiles {
    TASTY_SEAT_RESIDENT(Io);

public:
    struct OpenFile {
        std::unique_ptr<svc::IFile> file{};
        DosOpenMode::Access access{};
    };

    [[nodiscard]] ShareFileKey add(OpenFile opened);
    [[nodiscard]] infra::OptRef<OpenFile> find(ShareFileKey key);

    void close(ShareFileKey key);

    void clear() noexcept;

private:
    std::map<ShareFileKey, OpenFile> files_{};
    ShareFileKey last_{ShareFileKey::first()};
};

[[nodiscard]] svc::OpenMode host_open_mode(DosOpenMode::Access access) noexcept;

}
