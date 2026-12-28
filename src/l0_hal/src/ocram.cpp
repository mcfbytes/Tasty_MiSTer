// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/ocram.h"

#include <cstdio>
#include <string_view>
#include <utility>

#include "hal/axi.h"
#include "hal/phys_region.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "infra/seat_owner_main.h"
#include "infra/seat_owner_rt.h"
#include "infra/seat_owner_ui.h"

namespace mister::hal::ocram {

Ex<Window> Window::map(const OcramNode& node) noexcept {

    const PhysRegion& region = node.region();
    const infra::ByteCount span = infra::ByteCount::of(region.len);
    if (span < control::kSpan || kWireSpan < span) {
        return std::unexpected(span.refusal(Errc::slot_range, ERR_SITE()));
    }
    auto mapped = node.path == OcramMapPath::NodeOnly
        ? detail::map_node(node.decl.uio_name, os::MapLength{region.len})
        : detail::map_named(node.decl.uio_name, region.phys, region.len);
    if (!mapped)
        return std::unexpected(mapped.error());

    if (!mapped->via_uio) {
        const std::string_view uio = node.decl.uio_name.empty() ? "(none named)"
                                                                : node.decl.uio_name;
        std::fprintf(
            stderr,
            "mister: OCRAM: \"%s\" mapped via /dev/mem: UIO node %.*s did not map\n",
            region.name.data(),
            static_cast<int>(uio.size()),
            uio.data()
        );
    }
    return Window(std::move(mapped->pages), mapped->lead, infra::ByteOffset{region.len});
}

template class RingWriter<seat_owner::Ui>;
template class RingWriter<seat_owner::Io>;
template class RingWriter<seat_owner::Main>;
template class RingWriter<seat_owner::RT>;
template class RingReader<seat_owner::Io>;

}
