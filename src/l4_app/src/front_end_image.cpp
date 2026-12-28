// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/front_end_image.h"

#include <optional>
#include <string_view>

#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/card_dirs.h"

namespace mister::app {

bool names_front_end_image(std::string_view rel, XmlKind kind) noexcept {
    return kind == XmlKind::Rbf && infra::ieq(infra::basename(rel), kFrontEndImage);
}

bool names_sd_root_front_end(std::string_view resolved) noexcept {
    if (!infra::ieq(infra::basename(resolved), kFrontEndImage))
        return false;

    const std::optional<std::string_view> dir = infra::dirname(resolved);
    return !dir || *dir == svc::kSdRoot;
}

}
