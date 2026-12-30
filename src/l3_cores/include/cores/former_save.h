// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::svc {
class CardWriter;
class Vfs;
}

namespace mister::cores {

struct SavePlaces {
    std::string stock;
    std::string former;
};

[[nodiscard]] Ex<std::string> save_to_mount(
    SavePlaces at,
    const svc::Vfs& vfs,
    svc::CardWriter& card
);

}
