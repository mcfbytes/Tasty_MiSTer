// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/dos_open_files.h"

#include <utility>

namespace mister::cores::x86 {

ShareFileKey DosOpenFiles::add(OpenFile opened) {
    TASTY_SEAT_BODY(DosOpenFiles);
    ShareFileKey key = last_.next();
    while (files_.contains(key))
        key = key.next();
    last_ = key;
    files_.emplace(key, std::move(opened));
    return key;
}

infra::OptRef<DosOpenFiles::OpenFile> DosOpenFiles::find(ShareFileKey key) {
    TASTY_SEAT_BODY(DosOpenFiles);
    const auto it = files_.find(key);
    if (it == files_.end())
        return {};
    return infra::OptRef<OpenFile>{it->second};
}

void DosOpenFiles::close(ShareFileKey key) {
    TASTY_SEAT_BODY(DosOpenFiles);
    files_.erase(key);
}

void DosOpenFiles::clear() noexcept {
    TASTY_SEAT_BODY(DosOpenFiles);
    files_.clear();
    last_ = ShareFileKey::first();
}

svc::OpenMode host_open_mode(DosOpenMode::Access access) noexcept {
    switch (access) {
        case DosOpenMode::Access::Read:
            return svc::OpenMode::Read;
        case DosOpenMode::Access::Write:
        case DosOpenMode::Access::ReadWrite:
            return svc::OpenMode::ReadWrite;
    }
    return svc::OpenMode::Read;
}

}
