// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/n64/n64_loader.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <utility>

#include "cores/held_saves.h"
#include "cores/n64/n64_file_route.h"
#include "cores/n64/n64_load_map.h"
#include "cores/n64/n64_path.h"
#include "cores/n64/n64_rom.h"
#include "cores/n64/n64_save_layout_key.h"
#include "cores/n64/save_rows.h"
#include "cores/save_row_count.h"
#include "cores/n64dd/n64dd_geometry.h"
#include "cores/n64dd/n64dd_system_area.h"
#include "infra/byte_view.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/card_dirs.h"
#include "svc/games_home.h"

namespace mister::cores::n64 {

namespace {

constexpr std::string_view kDefaultPakFolder = "GAMEBOY";
constexpr std::string_view kPakSaveSuffix = ".sav";

[[nodiscard]] bool rom_size_ok(proto::FileSize size) noexcept {
    return size.within(
        proto::FileSize{n64::kMinRomBytes},
        proto::FileSize{std::numeric_limits<std::uint32_t>::max()}
    );
}

[[nodiscard]] bool has_pak_row(const n64::SaveRows& saves) noexcept {
    return std::ranges::contains(
        std::span(saves.kinds).first(saves.count.size()),
        n64::SaveRowKind::Tpak
    );
}

[[nodiscard]] proto::ImageTag rows_tag(const n64::SaveRows& saves) noexcept {
    return n64::SaveLayoutKey{.cart = saves.cart, .tpak = has_pak_row(saves), .rows = saves.count}
        .to_tag();
}

[[nodiscard]] bool held_covers(
    const std::optional<HeldSaves>& held,
    const HeldSaves& want
) noexcept {
    const n64::SaveLayoutKey key = n64::layout_key_from_tag(want.rows);
    if (key.rows.none())
        return true;
    if (!held)
        return false;
    if (*held == want)
        return true;
    const bool cart_alone = key.cart != n64::MemoryType::None
        && !key.tpak
        && key.rows == n64::kOneSaveRow;
    return cart_alone && n64::layout_key_from_tag(held->rows).cart == key.cart;
}

}

Ex<LoadPlan> N64Loader::plan(const LoadAsk& ask, const proto::StatusWord& status) {
    TASTY_SEAT_BODY(N64Loader);
    facts_save_.clear();
    const n64::FileRoute r = n64::file_route(ask.index.io());
    if (ask.size != proto::FileSize{} && r == n64::FileRoute::DiskImage)
        return plan_disk_(ask, status);
    if (ask.size != proto::FileSize{} && r == n64::FileRoute::Ipl) {
        LoadPlan p{};
        p.count = 1;
        if (ask.load_addr == hal::FabricAddr{} || !ipl_.plan_row(p.rows[0], ask.path, true)) {
            return std::unexpected(ask.load_addr.refusal(Errc::bad_format, ERR_SITE()));
        }
        p.rows[0].place = ask.load_addr;
        p.rows[0].index = ask.index;
        slab_ = n64::LoadFacts{};
        slab_.edit = proto::StatusEdit::seeded(status);
        concluded_ = false;
        return p;
    }

    if (r == n64::FileRoute::Pif) {
        LoadPlan p{};
        p.count = 1;
        p.rows[0].index = ask.index;
        return p;
    }
    if (ask.size != proto::FileSize{} && r == n64::FileRoute::GameBoy)
        return plan_pak_(ask, status);
    return plan_rom_(ask, status);
}

LoadPlan N64Loader::plan_pak_(const LoadAsk& ask, const proto::StatusWord& status) {
    const std::string_view image = svc::from_root(ask.path, vfs_);
    const bool changed = memo_.pak_image.empty() || memo_.pak_image.view() != image;
    if (changed && !memo_.pak_image.assign(image))
        memo_.pak_image.clear();

    LoadPlan p{};
    p.count = 1;
    p.rows[0].index = ask.index;

    const n64::Options opts{status};
    const bool cart = !memo_.last_boot.empty();
    const bool pak = cart && opts.tpak();
    const bool pak_mounted = !memo_.held_saves
        || n64::layout_key_from_tag(memo_.held_saves->rows).tpak;

    if (!pak && !pak_mounted)
        return p;

    n64::LoadFacts slab{};
    slab.kind = n64::FactsKind::SaveSwap;
    if (cart)
        slab.saves = n64::plan_saves(opts.cart_save_type(), pak, opts.cpak());
    HeldSaves want{.rows = rows_tag(slab.saves)};
    if (pak)
        want.pak = pak_save_();

    SaveSwap swap{};
    if (cart)
        swap.image = memo_.last_boot.view();
    swap.refused = opts.tpak() && !cart;
    swap.save = want.pak.view();
    swap.held = want;

    if ((pak && changed) || !held_covers(memo_.held_saves, want)) {
        swap.reload = n64::opt::kReloadSave;
        swap.pulse = n64::kReloadPulse;
    }
    if (memo_.held_saves != want)
        memo_.held_saves.reset();
    const std::span<const std::uint8_t> bytes = infra::byte_cast<const std::uint8_t>(
        infra::bytes_of(slab)
    );
    swap.facts.assign(bytes.begin(), bytes.end());
    p.swap = std::move(swap);
    return p;
}

SavePath N64Loader::pak_save_() {
    SavePath out{};
    const std::string_view image = memo_.pak_image.view();
    if (image.empty())
        return out;
    std::string_view rest = image;
    if (rest.starts_with(svc::kGamesDir))
        rest.remove_prefix(svc::kGamesDir.size());
    if (rest != image && rest.starts_with('/')) {
        rest.remove_prefix(1);
        if (const auto cut = rest.find('/'); cut != std::string_view::npos) {
            const std::string_view dir = rest.substr(0, cut);
            if (!folders_.save.view().starts_with(dir) && dir.size() <= FolderName::kCapacity)
                memo_.pak_folder.assign(dir);
        }
    }
    const std::string_view folder = memo_.pak_folder.empty() ? kDefaultPakFolder
                                                             : memo_.pak_folder.view();
    const bool ok = out.assign(svc::kSavesPrefix)
        && out.append(folder)
        && out.append("/")
        && out.append(infra::stem(image))
        && out.append(kPakSaveSuffix);
    if (!ok)
        out.clear();
    return out;
}

Ex<LoadPlan> N64Loader::plan_rom_(const LoadAsk& ask, const proto::StatusWord& status) {
    LoadPlan p{};
    p.count = 1;
    p.rows[0].index = ask.index;
    if (!rom_size_ok(ask.size)) {
        memo_.last_boot.clear();
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), ask.size.detail()});
    }
    rom_.begin(slab_, ask.size, status, ask.path);
    concluded_ = false;
    p.rows[0].shaped = true;
    p.rows[0].shape = n64::shape_key_of(n64::PassKind::Rom);

    if (ask.load_addr != hal::FabricAddr{}) {
        p.rows[0].dest = RowDest::Window;
        p.rows[0].place = ask.load_addr;
    }
    return p;
}

Ex<LoadPlan> N64Loader::plan_disk_(const LoadAsk& ask, const proto::StatusWord& status) {

    if (ask.load_addr == hal::FabricAddr{})
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    slab_ = n64::LoadFacts{};
    slab_.edit = proto::StatusEdit::seeded(status);
    auto d = n64::DiskPass::open(vfs_, ask, folders_);
    if (!d)
        return std::unexpected(d.error());
    disk_ = std::move(*d);
    concluded_ = false;

    LoadPlan p{};
    TransferRow& row = p.rows[p.count++];
    row.dest = RowDest::Window;
    row.placed = true;
    row.shape = n64::shape_key_of(n64::PassKind::Disk);
    row.index = ask.index;
    row.place = ask.load_addr;
    row.source = disk_->path();
    row.file_len = proto::FileSize{n64dd::kNddBytes};
    row.extent = proto::FileSize{n64dd::kFlatBytes};
    plan_autoload_(p);
    return p;
}

void N64Loader::plan_autoload_(LoadPlan& p) {
    const std::string_view disk = disk_->path();

    Path cart_path{};
    const bool cart = cart_path.assign(
                          disk.substr(0, disk.size() - infra::extension_any_sep(disk).size())
                      )
        && cart_path.append(".rom")
        && vfs_.probe().file_exists(cart_path.view());

    Path ipl_path{};
    bool ok = ipl_path.assign(infra::dir_prefix_any_sep(disk));
    ok = ok && ipl_path.append("dd_bios.rom");
    if (!ok || !vfs_.probe().file_exists(ipl_path.view())) {
        const auto resolved = vfs_.find_in(
            {.dir = svc::find_games_dir(folders_.home.view(), vfs_),
             .name = n64dd::root_ipl_name(disk_->area().region)}
        );

        if (!resolved || n64::same_file(memo_.last_boot.view(), *resolved)) {
            ipl_path.clear();
        } else if (!ipl_path.assign(*resolved)) {
            ipl_path.clear();
        }
    }
    if (!ipl_path.empty()) {
        TransferRow& row = p.rows[p.count];

        if (!ipl_.plan_row(row, ipl_path.view(), !cart))
            return;
        row.index = proto::WideIoIndex::of(cart ? n64::kDdIplPreloadIndex : n64::kDdIplIndex, 0);
        row.place = n64::kDdIplLoadAddr;
        ++p.count;
    }
    if (!cart)
        return;
    auto f = vfs_.open(cart_path.view(), svc::OpenMode::Read);
    const auto size = f ? (*f)->size() : Ex<svc::FileSize>{std::unexpected(f.error())};
    if (!size || !rom_size_ok(*size))
        return;
    rom_.defer_cart(*size);
    TransferRow& row = p.rows[p.count++];
    row.dest = RowDest::Window;
    row.shaped = true;
    row.shape = n64::shape_key_of(n64::PassKind::Rom);
    row.index = proto::WideIoIndex::of(n64::kRomIndex, 0);
    row.place = n64::kRomLoadAddr;
    row.source = cart_path.view();
    row.file_len = *size;
    row.savestates = true;
}

n64::IRowPass* N64Loader::pass_(n64::PassKind kind) noexcept {
    switch (kind) {
        case n64::PassKind::Rom:
            return &rom_;
        case n64::PassKind::Ipl:
            return &ipl_;
        case n64::PassKind::Disk:
            return disk_.get();
    }
    return nullptr;
}

void N64Loader::shape(const TransferRow& row, std::span<std::uint8_t> piece, proto::FileOffset at) {
    TASTY_SEAT_BODY(N64Loader);
    const auto kind = n64::pass_kind_of(row.shape);
    n64::IRowPass* const pass = kind ? pass_(*kind) : nullptr;
    if (pass == nullptr) {
        bad_row_ = true;
        return;
    }
    const n64::PiecePlace placed = at == proto::kFileStart ? n64::PiecePlace::First
                                                           : n64::PiecePlace::Later;
    bad_row_ = false;
    current_ = kind;
    pass->shape(row, slab_, piece, placed);
    if (placed != n64::PiecePlace::First)
        return;
    concluded_ = false;
    landing_.reset();

    if (*kind == n64::PassKind::Rom || slab_.kind == n64::FactsKind::IplBoot)
        memo_.forget_boot();
}

Ex<void> N64Loader::place(
    const TransferRow& row,
    std::span<const std::uint8_t> piece,
    proto::FileOffset,
    ICoreWindow& window
) {
    TASTY_SEAT_BODY(N64Loader);
    const auto kind = n64::pass_kind_of(row.shape);
    if (!kind)
        return std::unexpected(row.shape.refusal(Errc::bad_format, ERR_SITE()));
    n64::IRowPass* const pass = pass_(*kind);
    if (pass == nullptr)
        return std::unexpected(row.shape.refusal(Errc::bad_format, ERR_SITE()));
    bad_row_ = false;
    current_ = kind;
    return pass->place(piece, window);
}

Ex<bool> N64Loader::conclude(const TransferRow& row, ICoreWindow& window) {
    TASTY_SEAT_BODY(N64Loader);
    const auto kind = n64::pass_kind_of(row.shape);
    if (!kind)
        return std::unexpected(row.shape.refusal(Errc::bad_format, ERR_SITE()));
    n64::IRowPass* const pass = pass_(*kind);
    if (pass == nullptr)
        return false;
    bad_row_ = false;
    current_ = kind;
    return pass->conclude(window);
}

Ex<void> N64Loader::finish(infra::OptRef<ICoreWindow> window) {
    TASTY_SEAT_BODY(N64Loader);
    n64::IRowPass* const pass = (!bad_row_ && current_) ? pass_(*current_) : nullptr;
    if (pass == nullptr)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    const Ex<bool> done = pass->finish(slab_, window);
    if (!done)
        return std::unexpected(done.error());
    concluded_ = *done;
    const bool cart = concluded_ && slab_.kind == n64::FactsKind::Rom;

    facts_save_ = cart && has_pak_row(slab_.saves) ? pak_save_() : SavePath{};

    landing_.reset();
    if (cart)
        landing_ = HeldSaves{.rows = rows_tag(slab_.saves), .pak = facts_save_};
    if (concluded_ && slab_.kind == n64::FactsKind::IplBoot)
        landing_ = HeldSaves{};
    return {};
}

GameMark N64Loader::game_mark() const noexcept {
    TASTY_SEAT_BODY(N64Loader);
    const RomFacts& rom = rom_.facts_;
    if (disk_ || rom.cart_id.empty())
        return {.records = false};
    GameMark mark{.crc = rom.crc32};
    mark.serial.assign(rom.cart_id.view());
    return mark;
}

void N64Loader::landed() noexcept {
    TASTY_SEAT_BODY(N64Loader);
    const std::optional<HeldSaves> now = std::exchange(landing_, std::nullopt);
    if (!now || !current_)
        return;
    if (n64::IRowPass* const pass = pass_(*current_))
        pass->landed();
    memo_.hold(*now);
}

std::span<const std::uint8_t> N64Loader::facts() const noexcept {
    TASTY_SEAT_BODY(N64Loader);
    if (!concluded_)
        return {};
    return infra::byte_cast<const std::uint8_t>(infra::bytes_of(slab_));
}

}
