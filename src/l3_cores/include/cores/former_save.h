// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

namespace mister::svc {
class CardWriter;
class Vfs;
}

namespace mister::cores {

struct SavePlaces {
    std::string stock;
    std::string former;
};

[[nodiscard]] std::string save_to_mount(SavePlaces at, const svc::Vfs& vfs, svc::CardWriter& card);

}
