// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/n64/n64_disk_pass.h"
#include "infra/span_cut.h"

#include <algorithm>

#include "cores/n64dd/n64dd_ram_save.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"

namespace mister::cores::n64 {

namespace {
using Presence = svc::StorageProbe::Presence;
}

Ex<std::unique_ptr<DiskPass>> DiskPass::open(
    const svc::Vfs& vfs,
    const LoadAsk& ask,
    const CoreFolders& folders
) {
    auto file = vfs.open(ask.path, svc::OpenMode::Read);
    if (!file)
        return std::unexpected(file.error());
    auto d = std::unique_ptr<DiskPass>(new DiskPass(vfs));
    auto area = n64dd::read_system_area(**file);
    if (!area)
        return std::unexpected(area.error());
    d->area_ = *area;
    if (auto m = n64dd::DiskMap::build_into(d->map_, d->area_); !m)
        return std::unexpected(m.error());
    d->expander_.start(d->map_);
    if (!d->path_.assign(ask.path))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 1});

    if (const auto ram = n64dd::ram_save_path(ask.path, folders.save.view()))
        d->ram_path_ = *ram;

    if (!folders.former.empty()) {
        const auto there = vfs.probe().presence(d->ram_path_.view());
        if (!there)
            return std::unexpected(there.error());
        const auto was = n64dd::ram_save_path(ask.path, folders.former.view());
        if (*there == Presence::Absent && was) {
            const auto older = vfs.probe().presence(was->view());
            if (!older)
                return std::unexpected(older.error());
            if (*older == Presence::Present)
                d->ram_path_ = *was;
        }
    }
    d->load_addr_ = ask.load_addr;
    return d;
}

Ex<void> DiskPass::place(std::span<const std::uint8_t> piece, ICoreWindow& window) {
    TASTY_SEAT_BODY(DiskPass);
    return expander_.feed(piece, window);
}

Ex<bool> DiskPass::conclude(ICoreWindow& window) {
    TASTY_SEAT_BODY(DiskPass);

    if (!expander_.complete())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    return load_ram_step_(window);
}

Ex<bool> DiskPass::load_ram_step_(ICoreWindow& window) {
    const proto::FileSize total = map_.ram_bytes();
    if (!ram_checked) {
        ram_checked = true;
        if (total.empty() || ram_path_.empty())
            return false;

        const auto there = vfs_.probe().presence(ram_path_.view());
        if (!there)
            return std::unexpected(there.error());
        if (*there == Presence::Absent)
            return false;
        auto f = vfs_.open(ram_path_.view(), svc::OpenMode::ReadWhole);
        if (!f)
            return std::unexpected(f.error());
        auto size = (*f)->size();
        if (!size)
            return std::unexpected(size.error());

        if (*size != total)
            return false;
        ram_file_ = std::move(*f);
        ram_off = proto::kFileStart;
    }
    if (!ram_file_)
        return false;

    const proto::FileSize staged = proto::FileSize::of(std::span<std::uint8_t>(ram_buf));
    const std::span<std::uint8_t> piece = infra::affine::first(
        std::span<std::uint8_t>(ram_buf),
        ram_off.remaining_in(total).min(staged)
    );
    if (auto r = ram_file_->read_exact_at(ram_off, std::as_writable_bytes(piece)); !r) {
        return std::unexpected(r.error());
    }
    Ex<void> placed{};
    map_.for_each_ram_run(
        ram_off,
        proto::FileSize::of(piece),
        [&](n64dd::FlatOffset flat, std::size_t at, std::size_t n) {
            if (!placed)
                return;
            auto w = flat.write_via(window, std::as_bytes(piece.subspan(at, n)));
            if (!w)
                placed = std::unexpected(w.error());
        }
    );
    if (!placed)
        return std::unexpected(placed.error());
    ram_off += proto::FileSize::of(piece);
    if (total.holds(ram_off))
        return true;
    ram_loaded = total;
    ram_file_.reset();
    return false;
}

Ex<bool> DiskPass::finish(LoadFacts& slab, infra::OptRef<ICoreWindow>) {
    TASTY_SEAT_BODY(DiskPass);
    if (!expander_.complete())
        return false;

    slab = LoadFacts{};
    slab.kind = FactsKind::Disk;
    slab.load_addr = load_addr_;
    return true;
}

}
