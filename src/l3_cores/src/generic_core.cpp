// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/generic_core.h"

#include <memory>

#include "infra/prelude.h"

namespace mister::cores {

Ex<void> GenericCore::do_adopt(proto::link::Wire&, const CoreAdopt&) {

    return {};
}

Ex<void> GenericCore::on_mount(proto::link::Wire&, IoIndex slot, const MountedPath& p) {

    return stream_.mount(slot, p);
}

std::unique_ptr<Core> make_generic(const CoreProfile& p, const CoreGrant& g) {
    return std::make_unique<GenericCore>(p, g.services);
}

}
