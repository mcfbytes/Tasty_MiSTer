// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/neogeo/neogeo_loader.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <span>
#include <utility>

#include "cores/former_save.h"
#include "cores/neogeo/neo_header.h"
#include "cores/neogeo/neo_quirk.h"
#include "cores/neogeo/neo_transform.h"
#include "cores/neogeo/neogeo_file_index.h"
#include "cores/neogeo/romset_file.h"
#include "cores/neogeo/romset_plan.h"
#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/card_dirs.h"
#include "svc/card_writer.h"
#include "svc/games_home.h"
#include "svc/read_bounded.h"

namespace mister::cores::neogeo {

std::string make_path(std::string_view root, std::string_view name) {
    std::string path(root);
    while (name.starts_with("../")) {
        name.remove_prefix(3);
        path.resize(infra::dir_or_self(path).size());
    }
    path += '/';
    path.append(name);
    return path;
}

std::string save_path(std::string_view core, std::string_view pick) {
    std::string out = svc::card_rel({svc::kSavesDir, core});
    out += '/';
    out += infra::stem(pick);
    out += ".sav";
    return out;
}

namespace {

[[nodiscard]] bool is_prom_name(std::string_view path) noexcept {
    return infra::ieq(infra::basename(path), "prom");
}

[[nodiscard]] neogeo::Shape entry_shape(const neogeo::RomsetFile& e) noexcept {
    using neogeo::FileClass;
    switch (e.index.class_of()) {
        case FileClass::Fix:
            return neogeo::Shape::Fix;
        case FileClass::Spr:
            return e.swap ? neogeo::Shape::SprDblSwap : neogeo::Shape::SprDbl;
        case FileClass::Raw:
            break;
    }
    return neogeo::Shape::None;
}

constexpr proto::FileSize kMaxXmlBytes{16u * 1024u * 1024u};

[[nodiscard]] constexpr bool fits_path(std::string_view path) noexcept {
    return path.size() < NeoGeoLoader::kPathChars;
}

}

using RowIx = LoadPlan::RowIx;

class PlanWalk final {
public:
    PlanWalk(const svc::Vfs& vfs, const CoreProfile& profile, const CoreFolders& folders) noexcept
        : vfs_(&vfs),
          profile_(&profile),
          folders_(&folders) {}

    [[nodiscard]] Ex<void> cart(std::string_view pick, const proto::StatusWord& status);

    [[nodiscard]] Ex<void> cd(std::string_view pick, const proto::StatusWord& status);

    struct Result {
        LoadPlan plan;
        WalkTally tally;
        std::string missing{};
        proto::FileSize sprites_end{};
    };

    [[nodiscard]] Result take() noexcept { return std::move(result_); }

private:
    struct Span {
        std::uint32_t size = 0;
        proto::FileSize rest{};
    };

    [[nodiscard]] std::optional<Span> entry_span(
        std::string_view path,
        proto::FileOffset at,
        std::uint32_t size
    ) const;
    [[nodiscard]] bool exists(std::string_view path) const;
    [[nodiscard]] std::string home_dir(std::string_view dir) const;
    [[nodiscard]] Ex<void> frame_save(std::string_view pick);

    [[nodiscard]] Ex<std::uint32_t> add_entry(const RomsetFile& e);

    [[nodiscard]] Ex<void> flush_crom();

    void note_extent_(FileIndex index, proto::FileSize told) noexcept;
    [[nodiscard]] proto::FileSize sprites_end_() const noexcept;
    [[nodiscard]] Ex<RowIx> add_row(std::string_view path, RowDest dest);
    [[nodiscard]] Ex<std::uint32_t> add_crom(const RomsetFile& e);
    [[nodiscard]] Ex<std::uint32_t> add_rom(
        std::string_view path,
        const RomsetFile& e,
        std::uint32_t concat
    );
    [[nodiscard]] Ex<void> add_notify(const PostNotify& n);
    [[nodiscard]] Ex<bool> add_lo_rom(std::string_view home);
    [[nodiscard]] Ex<void> add_fill();
    [[nodiscard]] Ex<std::optional<std::uint32_t>> add_neo(std::string_view pick);
    [[nodiscard]] Ex<std::optional<std::uint32_t>> add_xml(
        std::string_view pick,
        std::string_view home
    );

    Result result_{};
    const svc::Vfs* vfs_;
    const CoreProfile* profile_;
    const CoreFolders* folders_;
    std::uint32_t crom_sz_ = 0;
    proto::FileSize sprite_run_{};
    proto::FileOffset sprites_at_{};
    std::optional<RowIx> last_crom_;
};

Ex<void> PlanWalk::cart(std::string_view pick, const proto::StatusWord& status) {
    const auto romset = infra::leaf_in_dir(pick);
    if (!romset)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    result_.plan.frame.hold_reset = true;
    const std::string home = home_dir({});
    if (auto r = add_notify(neogeo::make_conf_notify(0)); !r)
        return std::unexpected(r.error());

    std::optional<std::uint32_t> applied;
    if (infra::iends_with(pick, ".neo")) {
        auto r = add_neo(pick);
        if (!r)
            return std::unexpected(r.error());
        applied = *r;
    } else {
        auto r = add_xml(pick, home);
        if (!r)
            return std::unexpected(r.error());
        if (result_.plan.frame.refused)
            return {};
        applied = *r;
    }

    if (*romset != "debug") {
        const std::string uni = neogeo::make_path(home, "uni-bios.rom");
        std::string_view bios = status.get_bit(neogeo::kMvsBit) ? "sp-s2.sp1" : "neo-epo.sp1";
        if (!status.get_bit(neogeo::kOriginalBiosBit) && exists(uni))
            bios = "uni-bios.rom";
        const std::string path = neogeo::make_path(home, bios);
        const neogeo::RomsetFile
            e{.path = path, .index = neogeo::FileIndex::Bios, .offset = 0, .size = 0x20000};
        if (auto r = add_entry(e); !r)
            return std::unexpected(r.error());
    }
    if (auto r = flush_crom(); !r)
        return std::unexpected(r.error());
    const std::string sfix = neogeo::make_path(home, "sfix.sfix");
    const neogeo::FileIndex sfix_index = neogeo::FileIndex::Sfix;
    const neogeo::RomsetFile fix{.path = sfix, .index = sfix_index};
    if (auto r = add_entry(fix); !r)
        return std::unexpected(r.error());
    if (auto r = add_lo_rom(home); !r)
        return std::unexpected(r.error());
    result_.sprites_end = sprites_end_();

    result_.tally.config = applied.value_or(0u);
    if (auto r = add_notify(neogeo::make_conf_notify(result_.tally.config)); !r)
        return std::unexpected(r.error());
    if (auto r = frame_save(pick); !r)
        return std::unexpected(r.error());
    return {};
}

Ex<void> PlanWalk::cd(std::string_view pick, const proto::StatusWord& status) {
    const auto romset = infra::leaf_in_dir(pick);
    if (!romset)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 3});
    result_.plan.frame.hold_reset = true;
    const std::string home = home_dir(profile_->host.cue_browse_dir);
    if (auto r = add_notify(neogeo::make_conf_notify(neogeo::kCdEnBit)); !r)
        return std::unexpected(r.error());
    if (*romset != "debug") {
        if (auto r = add_fill(); !r)
            return std::unexpected(r.error());
        const std::string uni = neogeo::make_path(home, "uni-bioscd.rom");
        std::string_view bios = status.get_bit(neogeo::kCdzBit) ? "neocd.bin" : "top-sp1.bin";
        if (!status.get_bit(neogeo::kOriginalBiosBit) && exists(uni))
            bios = "uni-bioscd.rom";
        const std::string path = neogeo::make_path(home, bios);
        const neogeo::RomsetFile e{
            .path = path,
            .index = neogeo::FileIndex::Bios,
            .offset = 0,
            .size = neogeo::kCdBiosBytes
        };
        if (auto r = add_entry(e); !r)
            return std::unexpected(r.error());
    }
    if (auto r = flush_crom(); !r)
        return std::unexpected(r.error());
    auto lo = add_lo_rom(home);
    if (!lo)
        return std::unexpected(lo.error());
    if (!*lo) {
        if (auto r = add_lo_rom(home_dir({})); !r)
            return std::unexpected(r.error());
    }
    result_.sprites_end = sprites_end_();
    result_.tally.config = neogeo::kCdEnBit;
    if (auto r = add_notify(neogeo::make_conf_notify(result_.tally.config)); !r)
        return std::unexpected(r.error());
    if (auto r = frame_save(pick); !r)
        return std::unexpected(r.error());
    result_.plan.frame.release_reset = false;
    return {};
}

Ex<void> PlanWalk::frame_save(std::string_view pick) {
    const std::string_view folder = folders_->save.view();
    SavePlaces at{.stock = neogeo::save_path(folder, pick), .former = {}};
    if (!folders_->former.empty())
        at.former = neogeo::save_path(folders_->former.view(), pick);
    svc::CardWriter card{*vfs_};

    (void)card.ensure_dir(svc::card_rel({svc::kSavesDir, folder}));
    auto save = save_to_mount(std::move(at), *vfs_, card);
    if (!save)
        return std::unexpected(save.error());
    if (!fits_path(*save))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 2});
    result_.plan.frame.save = std::move(*save);
    result_.plan.frame.release_reset = true;
    return {};
}

Ex<std::optional<std::uint32_t>> PlanWalk::add_neo(std::string_view pick) {
    std::optional<neogeo::NeoHeader> hdr;
    if (auto f = vfs_->open(pick, svc::OpenMode::Read)) {
        auto read = svc::read_bounded(**f, neogeo::kNeoHeaderBytes);
        if (read) {
            hdr = neogeo::parse_neo_header(infra::byte_cast<const std::uint8_t>(std::span(*read)));
        }
    }
    if (!hdr)
        return std::nullopt;
    const neogeo::CartQuirks q = neogeo::resolve_quirks(*hdr);
    const std::uint32_t expand = q.vrom_mirror ? 0u : neogeo::kVromSize;
    std::uint32_t off = static_cast<std::uint32_t>(neogeo::kNeoHeaderBytes);
    const auto tx = [&](std::uint32_t size, neogeo::RomsetFile e) -> Ex<void> {
        e.path = pick;
        e.offset = off;
        e.size = size;
        off += size;
        if (size == 0)
            return {};
        auto r = add_entry(e);
        if (!r)
            return std::unexpected(r.error());
        return {};
    };
    if (auto r = tx(hdr->p_size, {.index = neogeo::FileIndex::Prom}); !r)
        return std::unexpected(r.error());
    if (auto r = tx(hdr->s_size, {.index = neogeo::FileIndex::Srom}); !r)
        return std::unexpected(r.error());
    if (auto r = tx(hdr->m_size, {.index = neogeo::FileIndex::M1}); !r)
        return std::unexpected(r.error());
    if (auto r = tx(hdr->v1_size, {.index = neogeo::FileIndex::VromFirst, .expand = expand}); !r)
        return std::unexpected(r.error());
    neogeo::RomsetConfig cfg = q.config;
    cfg.use_pcm = 1;
    if (hdr->v2_size != 0) {
        cfg.use_pcm = 0;
        if (auto r = tx(hdr->v2_size, {.index = neogeo::FileIndex::VromB, .expand = expand}); !r)
            return std::unexpected(r.error());
    } else if (hdr->v1_size > neogeo::kVromSize) {
        cfg.use_pcm = 2;
    }
    if (auto r = tx(hdr->c_size, {.index = neogeo::FileIndex::Sprite, .swap = true}); !r)
        return std::unexpected(r.error());
    return neogeo::config_word(cfg, false);
}

Ex<std::optional<std::uint32_t>> PlanWalk::add_xml(std::string_view pick, std::string_view home) {
    const std::string root(pick);
    const bool dspack = exists(neogeo::make_path(root, "crom0"))
        && exists(neogeo::make_path(root, "prom"));
    std::string xml = neogeo::make_path(root, "romset.xml");
    if (!exists(xml)) {
        xml = neogeo::make_path(infra::dir_or_self(root), "romsets.xml");
        if (!exists(xml))
            xml = neogeo::make_path(home, "romsets.xml");
    }
    std::string doc;
    if (auto f = vfs_->open(xml, svc::OpenMode::ReadWhole)) {
        const auto sz = (*f)->size();
        if (sz && sz->within(proto::FileSize{1u}, kMaxXmlBytes)) {
            doc = sz->zeroed<std::string>();

            const auto got = svc::read_bounded_partial(
                **f,
                infra::byte_cast<std::byte>(std::span<char>(doc))
            );
            doc.resize(got.size());
        }
    }
    neogeo::RomsetPlan plan = neogeo::load_files(doc, neogeo::get_romset(pick));
    if (!dspack) {
        bool ok = plan.found;
        for (const neogeo::RomsetFile& f : plan.files) {
            if (!ok)
                break;
            if (!f.name.empty() && !exists(neogeo::make_path(root, f.name))) {
                result_.missing = "Missing " + f.name + " !";
                ok = false;
            }
        }
        if (!ok) {
            result_.plan.frame.refused = true;
            return std::nullopt;
        }
    }
    if (!plan.found)
        return std::nullopt;

    const auto load = [&](neogeo::RomsetFile& f) -> Ex<std::uint32_t> {
        f.path = neogeo::make_path(root, f.name);
        return add_entry(f);
    };
    int loaded = 0;
    for (neogeo::RomsetFile& f : plan.files) {
        auto r = load(f);
        if (!r)
            return std::unexpected(r.error());
        if (*r != 0)
            ++loaded;
    }
    neogeo::RomsetConfig cfg = plan.config;
    if (loaded == 0) {

        if (!plan.no_files_declared && plan.vromb_offset != 0 && !plan.force_pcm)
            cfg.use_pcm = 0;
        std::vector<neogeo::RomsetFile> fallback = neogeo::fallback_files(plan);
        for (neogeo::RomsetFile& f : fallback) {
            auto r = load(f);
            if (!r)
                return std::unexpected(r.error());
            if (*r != 0 && f.name == "vromb0" && !plan.force_pcm)
                cfg.use_pcm = 0;
        }
    }
    return neogeo::config_word(cfg, false);
}

std::optional<PlanWalk::Span> PlanWalk::entry_span(
    std::string_view path,
    proto::FileOffset at,
    std::uint32_t size
) const {
    auto f = vfs_->open(path, svc::OpenMode::Read);
    if (!f)
        return std::nullopt;
    const auto fs = (*f)->size();
    if (!fs)
        return std::nullopt;
    const proto::FileSize rest = at.remaining_in(*fs);
    if (size == 0)
        size = rest.min(proto::FileSize{std::numeric_limits<std::uint32_t>::max()}).low_word();
    return Span{.size = size, .rest = rest};
}

bool PlanWalk::exists(std::string_view path) const {
    if (vfs_->probe().dir_exists(path))
        return false;
    return vfs_->open(path, svc::OpenMode::Read).has_value();
}

std::string PlanWalk::home_dir(std::string_view dir) const {
    return svc::games_dir(!dir.empty() ? dir : folders_->home.view(), *vfs_);
}

Ex<RowIx> PlanWalk::add_row(std::string_view path, RowDest dest) {
    if (result_.plan.count >= result_.plan.rows.size())
        return std::unexpected(
            Error{Errc::slot_range, ERR_SITE(), static_cast<std::uint32_t>(result_.plan.count)}
        );
    if (!fits_path(path))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    const RowIx ix{result_.plan.count};
    TransferRow& r = result_.plan[ix];
    r = TransferRow{};
    r.dest = dest;
    r.bracket = RowBracket::None;
    r.source = path;
    ++result_.plan.count;
    return ix;
}

Ex<void> PlanWalk::add_notify(const PostNotify& n) {
    auto i = add_row({}, RowDest::Notify);
    if (!i)
        return std::unexpected(i.error());
    TransferRow& row = result_.plan[*i];
    row.index = proto::WideIoIndex{PostNotify::kIndex};
    row.notify = n;
    return {};
}

Ex<std::uint32_t> PlanWalk::add_entry(const neogeo::RomsetFile& e) {
    if (e.index.is_crom())
        return add_crom(e);
    if (auto r = flush_crom(); !r)
        return std::unexpected(r.error());
    auto first = add_rom(e.path, e, 0);
    if (!first)
        return std::unexpected(first.error());
    if (*first == 0) {
        result_.tally.skipped.add();
        return 0u;
    }
    std::uint32_t sz = *first;
    if (e.index == neogeo::FileIndex::Prom && is_prom_name(e.path)) {
        const std::string sibling = std::string(infra::dir_prefix(e.path)) + "prom1";
        auto second = add_rom(sibling, e, sz);
        if (!second)
            return std::unexpected(second.error());
        sz += *second;
    }
    result_.plan[RowIx{result_.plan.count - 1}].notify = neogeo::make_notify(e.index, sz);
    note_extent_(e.index, proto::FileSize{neogeo::notify_size(e.index, sz)});
    return sz;
}

void PlanWalk::note_extent_(FileIndex index, proto::FileSize told) noexcept {
    if (index == FileIndex::Sprite)
        sprite_run_ = std::max(sprite_run_, told);
    if (const auto at = index.sprites_after(told))
        sprites_at_ = *at;
}

proto::FileSize PlanWalk::sprites_end_() const noexcept {
    constexpr proto::FileOffset kSpritesFloor{0x30'0000};
    return std::max(sprites_at_, kSpritesFloor) + sprite_run_ - proto::FileOffset{};
}

Ex<void> PlanWalk::flush_crom() {
    if (crom_sz_ == 0)
        return {};
    const PostNotify n = neogeo::make_notify(neogeo::FileIndex::Sprite, crom_sz_);
    note_extent_(
        FileIndex::Sprite,
        proto::FileSize{neogeo::notify_size(FileIndex::Sprite, crom_sz_)}
    );
    crom_sz_ = 0;
    if (last_crom_) {
        result_.plan[*last_crom_].notify = n;
        last_crom_.reset();
        return {};
    }
    return add_notify(n);
}

Ex<std::uint32_t> PlanWalk::add_crom(const neogeo::RomsetFile& e) {
    const auto s = entry_span(e.path, proto::FileOffset{e.offset}, e.size);
    if (!s || s->size == 0) {
        result_.tally.skipped.add();
        return 0u;
    }
    const std::uint32_t end = e.index.crom_offset() + 2u * s->size;
    crom_sz_ = std::max(crom_sz_, end);
    const proto::FileSize readable = s->rest.min(proto::FileSize{s->size});
    if (readable.empty()) {
        result_.tally.skipped.add();
        return end;
    }
    auto i = add_row(e.path, RowDest::Window);
    if (!i)
        return std::unexpected(i.error());
    TransferRow& row = result_.plan[*i];
    row.shaped = true;
    row.shape = neogeo::shape_key_of(neogeo::Shape::Crom);
    row.index = e.index.wide();
    row.place = WindowSpot{
        .slot = neogeo::kMemWindowSlot,
        .offset = WindowOffset{e.index.crom_offset()}
    };
    row.stride = 2;
    row.lane = e.index.crom_lane();
    row.file_offset = proto::FileOffset{e.offset};
    row.file_len = readable;
    row.extent = readable * std::uint64_t{2};
    last_crom_ = *i;
    return end;
}

Ex<std::uint32_t> PlanWalk::add_rom(
    std::string_view path,
    const neogeo::RomsetFile& e,
    std::uint32_t concat
) {
    const auto s = entry_span(path, proto::FileOffset{e.offset}, e.size);
    if (!s || s->size == 0)
        return 0u;
    const std::uint32_t extent = e.expand != 0 ? e.expand : s->size;
    auto i = add_row(path, RowDest::Window);
    if (!i)
        return std::unexpected(i.error());
    TransferRow& row = result_.plan[*i];
    const neogeo::Shape shape = entry_shape(e);
    row.shaped = shape != neogeo::Shape::None;
    row.shape = neogeo::shape_key_of(shape);
    row.index = e.index.wide();
    row.place = neogeo::rom_place(e.index, concat);
    row.fill = row.shaped ? std::byte{} : std::byte{e.index.vrom_fill()};
    row.file_offset = proto::FileOffset{e.offset};
    row.file_len = neogeo::stock_read_len(s->size, extent, s->rest);
    row.extent = proto::FileSize{extent};
    return extent;
}

Ex<void> PlanWalk::add_fill() {
    auto i = add_row({}, RowDest::Window);
    if (!i)
        return std::unexpected(i.error());
    TransferRow& row = result_.plan[*i];
    const neogeo::FileIndex fill_index = neogeo::FileIndex::Fill;
    row.index = fill_index.wide();
    row.place = WindowSpot{.slot = neogeo::kMemWindowSlot};
    row.fill = neogeo::kFillPattern;
    row.extent = proto::FileSize{neogeo::kFillBytes};
    row.notify = neogeo::make_notify(fill_index, neogeo::kFillBytes, true);
    return {};
}

Ex<bool> PlanWalk::add_lo_rom(std::string_view home) {
    const std::string path = neogeo::make_path(home, "000-lo.lo");
    const auto s = entry_span(path, proto::kFileStart, neogeo::kLoRomBytes);
    if (!s)
        return false;
    auto i = add_row(path, RowDest::Payload);
    if (!i)
        return std::unexpected(i.error());
    TransferRow& row = result_.plan[*i];
    const neogeo::FileIndex lo_index = neogeo::FileIndex::LoRom;
    row.index = lo_index.wide();
    row.byte_words = true;
    row.file_len = s->rest.min(proto::FileSize{neogeo::kLoRomBytes});
    row.extent = proto::FileSize{neogeo::kLoRomBytes};
    return true;
}

Ex<LoadPlan> NeoGeoLoader::plan(const LoadAsk& ask, const proto::StatusWord& status) {
    TASTY_SEAT_BODY(NeoGeoLoader);
    message_.clear();
    if (!ask.disc && !walks_romset(profile_.slots, ask.index.io())) {
        LoadPlan p{};
        p.count = 1;
        p.rows[0].index = ask.index;
        return p;
    }
    neogeo::PlanWalk walk(*vfs_, profile_, folders_);
    const Ex<void> r = ask.disc ? walk.cd(ask.path, status) : walk.cart(ask.path, status);
    neogeo::PlanWalk::Result took = walk.take();
    walked_ = took.tally;
    message_ = std::move(took.missing);
    if (!r)
        return std::unexpected(r.error());

    if (!took.plan.frame.refused && ask.sdram_limit && took.sprites_end > *ask.sdram_limit)
        message_ = "Not enough memory!\nGraphics will be corrupted";
    return std::move(took.plan);
}

neogeo::IRomShape* NeoGeoLoader::shaper_(neogeo::Shape kind) noexcept {
    switch (kind) {
        case neogeo::Shape::None:
            return nullptr;
        case neogeo::Shape::Crom:
            return &spr_shape_;
        case neogeo::Shape::Fix:
            return &fix_shape_;
        case neogeo::Shape::SprDbl:
            return &spr_dbl_shape_;
        case neogeo::Shape::SprDblSwap:
            return &spr_dbl_swap_shape_;
    }
    return nullptr;
}

void NeoGeoLoader::shape(const TransferRow& row, std::span<std::uint8_t> piece, proto::FileOffset) {
    TASTY_SEAT_BODY(NeoGeoLoader);
    const std::optional<neogeo::Shape> kind = neogeo::shape_of(row.shape);
    if (!kind)
        return;
    neogeo::IRomShape* const shaper = shaper_(*kind);
    if (shaper == nullptr)
        return;
    shaper->transform(piece);
}

}
