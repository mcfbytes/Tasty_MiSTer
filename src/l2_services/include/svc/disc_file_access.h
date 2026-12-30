// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/file.h"
#include "svc/image_opener.h"

namespace mister::svc {

class DiscFileAccess final {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit DiscFileAccess(const IImageOpener& opener) noexcept : opener_(opener) {}

    [[nodiscard]] Ex<std::unique_ptr<IFile>> open_file(std::string_view path) const;

    [[nodiscard]] Ex<std::string> read_cue_text(std::string_view cue_path) const;

private:
    const IImageOpener& opener_;
};

}
