// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/atapi_disc.h"

namespace mister::cores::ide {

Ex<std::unique_ptr<AtapiDisc>> AtapiDisc::open(const svc::Vfs& vfs, std::string_view path) {

    std::unique_ptr<AtapiDisc> disc{new AtapiDisc()};
    if (auto mounted = disc->mount_(vfs, path); !mounted)
        return std::unexpected(mounted.error());
    return disc;
}

Ex<void> AtapiDisc::mount_(const svc::Vfs& vfs, std::string_view path) {
    TASTY_SEAT_BODY(AtapiDisc);
    if (auto built = holder_.create(vfs, kAtapiCuePolicy); !built)
        return built;
    return holder_.engine()->mount(path);
}

Ex<std::span<std::byte>> AtapiDisc::read_form(
    svc::disc::DiscForm form,
    proto::Lba lba,
    std::span<std::byte> dst,
    std::optional<svc::disc::SectorHeader> header
) {
    TASTY_SEAT_BODY(AtapiDisc);
    return holder_.read_form(form, lba, dst, header);
}

const svc::disc::Toc& AtapiDisc::toc() const noexcept {
    static constinit const svc::disc::Toc kNoTable{};
    const auto engine = holder_.engine();
    return engine ? engine->toc() : kNoTable;
}

}
