// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/device_facts.h"

namespace mister::svc::input {

bool DeviceFacts::same_node_as(const DeviceFacts& other) const noexcept {
    return devname == other.devname
        && mouse == other.mouse
        && uniq == other.uniq
        && id.key() == other.id.key()
        && id.version == other.id.version
        && id.bustype == other.id.bustype
        && id.name == other.id.name;
}

void DeviceFacts::inherit_identity_from(const DeviceFacts& src) {
    id.vid = src.id.vid;
    id.pid = src.id.pid;
    id.version = src.id.version;
    id.bustype = src.id.bustype;
    id.source = src.id.source;
    quirk = src.quirk;
    id.name = src.id.name;
    id.id = src.id.id;
}

}
