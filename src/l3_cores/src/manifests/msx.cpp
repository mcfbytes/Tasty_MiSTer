// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/manifests/msx.h"

#include <chrono>
#include <memory>

#include "cores/core_init_context.h"
#include "cores/generic_profile.h"
#include "cores/msx/msx_core.h"
#include "cores/msx/msx_save_frame.h"
#include "cores/msx/msx_save_servant.h"
#include "cores/servant_grant.h"
#include "hal/types.h"
#include "infra/ascii.h"
#include "infra/prelude.h"
#include "proto/link/link.h"
#include "proto/link/wire.h"
#include "proto/mailbox_bus.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"

namespace mister::cores::manifests {

[[nodiscard]] Ex<void> send_save_hello(proto::link::Wire& wire, CoreInitContext&) {
    proto::link::Link link{wire.port()};
    const Ex<hal::LinkWord> sent = link.command(proto::UioOp::NvramHello);
    link.close();
    if (!sent)
        return std::unexpected(sent.error());
    return {};
}

std::unique_ptr<Core> make_msx(const CoreProfile& p, const CoreGrant& g) {
    return std::make_unique<msx::MsxCore>(p, g.services);
}

std::unique_ptr<IMailboxServant> make_msx_save_servant(const ServantGrant& g) {
    if (!g.clock)
        return nullptr;
    return std::make_unique<msx::MsxSaveServant>(
        msx::MsxSaveServant::Wiring{.clock = *g.clock, .posts = g.posts}
    );
}

static_assert(kMsx.kind == CoreKind::Msx);
static_assert(infra::ieq(kMsx.name, "msx"), "msx.cpp: is_msx() is strcasecmp(orig_name, \"MSX\")");
static_assert(
    kMsx.start == kGenericProfile.start
        && kMsx.undeclared_role == kGenericProfile.undeclared_role
        && kMsx.undeclared_start_mount == kGenericProfile.undeclared_start_mount
        && kMsx.disk_formats.data() == kGenericProfile.disk_formats.data()
        && kMsx.slots.empty()
        && kMsx.boot_assets.empty()
        && kMsx.start_assets.empty(),
    "outside msx_init and msx_poll the core takes every generic arm of user_io.cpp"
);
static_assert(
    kMsx.services.size() == 1 && kMsx.services[0].period == std::chrono::milliseconds{100},
    "msx.cpp: msx_poll returns until CheckTimer(poll_timer), GetTimer(100)"
);
static_assert(
    msx::kInfoFrame.row().opcode == hal::LinkWord{0x70}
        && msx::kInfoFrame.max_words() == proto::FioWordCount{3}
        && msx::kOwnersLen.link_words() == proto::FioWordCount{60},
    "nvram_hps.sv: word n of an info window answers info(n - 1), and each of the three "
    "owners is 20 words"
);

}
