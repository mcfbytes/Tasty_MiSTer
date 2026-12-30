// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/n64/n64_core.h"
#include "cores/core_adopt.h"
#include "cores/fact_files.h"

#include <cstring>
#include <string_view>

#include "cores/n64/n64_load_facts.h"
#include "cores/n64/n64_load_map.h"
#include "cores/n64dd/n64dd_ram_save.h"
#include "cores/n64/save_rows.h"
#include "cores/stream_load_end.h"
#include "infra/endian.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "proto/link/core_session.h"
#include "proto/link/wire.h"

namespace mister::cores::n64 {

N64Core::N64Core(const CoreProfile& p, const HostServices& h)
    : Core(p, h),
      cheats_(h.clock, h.windows.named(n64::kN64Windows[0].region.name)),
      saves_(h.save_store) {}

using n64::SystemType;

Ex<void> N64Core::do_adopt(proto::link::Wire&, const CoreAdopt& a) {

    session_ = infra::OptRef<proto::link::CoreSession>{a.session};
    turbo_core_ = a.declares_turbo;
    const CoreFolders folders = a.folders.or_of(profile());
    former_dir_ = folders.former;

    if (!core_dir_.assign(folders.save.view())) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    return {};
}

Ex<void> N64Core::do_reset() {
    if (options_().cheats_enabled())
        cheats_.rearm_boot_codes();
    return {};
}

void N64Core::service_cheat_tick(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY(N64Core);
    if (!session_)
        return;

    saves_.note_layout(live_layout_());

    const n64::Options opts = options_();
    const SystemType system = opts.system() == SystemType::Pal ? SystemType::Pal : SystemType::Ntsc;

    const n64::CheatTick t = cheats_.tick(
        {.loaded = loaded_, .system = system, .enabled = opts.cheats_enabled(), .gs_pressed = false}
    );
    if (t == n64::CheatTick::Invalid)
        disable_cheats_(wire);
}

void N64Core::on_status_changed() noexcept {
    TASTY_SEAT_BODY(N64Core);
    if (!session_)
        return;
    saves_.note_layout(live_layout_());
}

Ex<proto::SessionParams> N64Core::stream_opening(const StreamAsk& ask) {
    TASTY_SEAT_BODY(N64Core);
    const proto::FioIndexByte index = ask.index;
    if (!session_)
        return std::unexpected(index.refusal(Errc::core_load, ERR_SITE()));
    const n64::FileRoute route = n64::stream_route(index.io());
    last_index_ = index;
    transfers_.add();
    bytes_sent_ = proto::FileSize{};
    if (route == n64::FileRoute::Rom) {
        loaded_ = false;
    } else {
        crc32_ = {};
    }

    (void)ext_.assign(infra::suffix_from_last_dot(ask.path));
    proto::SessionParams params{};
    params.ext = ext_.view();
    return params;
}

void N64Core::stream_closed(proto::link::Wire& wire, const StreamLoadEnd& end) noexcept {
    TASTY_SEAT_BODY(N64Core);
    bytes_sent_ = end.bytes;
    const n64::FileRoute route = n64::stream_route(end.index.io());

    const bool boots = route == n64::FileRoute::Rom || end.index.io() == n64::kDdIplIndex;
    if (!end.ok) {

        if (boots && session_) {
            plan_no_saves_({});
        } else {
            saves_.forget_plan();
        }
        return;
    }
    if (route != n64::FileRoute::Rom && route != n64::FileRoute::Ipl)
        return;
    if (boots)
        loaded_ = true;

    if (route == n64::FileRoute::Ipl)
        session_->post(wire, proto::StatusEdit{});
}

Ex<RowsMoved> N64Core::on_apply_load_facts(
    proto::link::Wire& wire,
    std::span<const std::uint8_t> facts,
    const FactFiles& files
) {

    saves_.forget_plan();
    const auto decoded = n64::LoadFacts::of(facts);
    if (decoded && decoded->kind == n64::FactsKind::Disk) {
        const auto order = n64dd::RamSaveOrder::of(decoded->load_addr, files.image, core_dir_);
        if (!order) {
            facts_refusals_.add();
            return std::unexpected(
                Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(facts.size())}
            );
        }
        disk_ = *order;
        return {};
    }
    if (!session_ || !decoded) {
        facts_refusals_.add();
        return std::unexpected(
            Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(facts.size())}
        );
    }
    const n64::LoadFacts& f = *decoded;

    if (f.kind == n64::FactsKind::SaveSwap) {
        if (auto r = saves_.plan(
                live_layout_(),
                files.image,
                core_dir_.view(),
                f.saves,
                former_dir_,
                files.save
            );
            !r) {
            save_plan_errors_.add();
        }
        return {};
    }
    session_->stage(f.edit);
    crc32_ = f.crc32;
    if (f.kind == n64::FactsKind::IplPreload)
        return {};
    if (f.kind == n64::FactsKind::IplBoot) {
        plan_no_saves_(files);
        return {};
    }

    if (auto r = session_->flush_status(wire); !r) {

        plan_no_saves_(files);
        return std::unexpected(r.error());
    }

    if (auto r = saves_.plan(
            live_layout_(),
            files.image,
            core_dir_.view(),
            f.saves,
            former_dir_,
            files.save
        );
        !r) {
        save_plan_errors_.add();
    }
    return {};
}

void N64Core::plan_no_saves_(const FactFiles& files) {
    if (auto r = saves_.plan(live_layout_(), files.image, core_dir_.view(), n64::SaveRows{}); !r)
        save_plan_errors_.add();
}

n64::Options N64Core::options_() const noexcept {
    return n64::Options{session_->status().value()};
}

void N64Core::disable_cheats_(proto::link::Wire& wire) noexcept {

    session_->post(wire, proto::StatusEdit::field(n64::opt::kCheats, proto::FieldValue{1}));
}

n64::SaveLayoutBits N64Core::live_layout_() const noexcept {
    const n64::Options opts = options_();
    return n64::SaveLayoutBits{
        .cart = opts.cart_save_type(),
        .tpak = opts.tpak(),
        .tpak_port = opts.controller(n64::PadPort::P1) == n64::PadType::PadWithTpak
    };
}

WindowJobBuild N64Core::order_ram_save_(WindowJobOrder& order) noexcept {
    if (!disk_)
        return nullptr;
    order.put(*disk_);
    return n64dd::kRamSaveKind;
}

WindowJobBuild N64Core::on_osd_open(WindowJobOrder& order) noexcept {
    TASTY_SEAT_BODY(N64Core);
    if (!loaded_ || !options_().autosave())
        return {};
    return order_ram_save_(order);
}

WindowJobBuild N64Core::on_reset_edge(
    const proto::ResetEdge& edge,
    WindowJobOrder& order
) noexcept {
    TASTY_SEAT_BODY(N64Core);
    const bool save_row = edge.source == proto::ResetSource::OsdToggle
        && !edge.ex
        && edge.bit == n64::opt::kSaveBackup.start;
    return save_row ? order_ram_save_(order) : nullptr;
}

bool N64Core::owes_flush(proto::IoIndex index) const noexcept {
    TASTY_SEAT_BODY(N64Core);
    const n64::FileRoute route = n64::stream_route(index);
    return disk_.has_value()
        && (route == n64::FileRoute::DiskImage || route == n64::FileRoute::Rom);
}

WindowJobBuild N64Core::take_flush(proto::IoIndex index, WindowJobOrder& order) noexcept {
    TASTY_SEAT_BODY(N64Core);
    const WindowJobBuild kind = order_ram_save_(order);
    if (n64::stream_route(index) == n64::FileRoute::DiskImage) {
        disk_.reset();
    }
    return kind;
}

}
