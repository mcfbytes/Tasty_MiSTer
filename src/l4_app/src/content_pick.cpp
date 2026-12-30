// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/content_pick.h"

#include <linux/input-event-codes.h>

#include "app/negotiated_core.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/dir_entry.h"
#include "svc/vfs.h"
#include "svc/asset_name.h"

namespace mister::app {

ContentPick::ContentPick(const Wiring& w) noexcept
    : ftx_level_cell_(w.ftx_level_cell),
      vfs_(w.vfs),
      window_map_(w.window_map),
      status_cell_(w.status_cell),
      aperture_(w.aperture),
      notices_(w.notices),
      mount_refusals_(w.mount_refusals),
      held_keys_(w.held_keys) {}

bool ContentPick::shift_held_() const {
    if (!held_keys_)
        return false;
    const auto sample = held_keys_->sample();
    return sample
        && (sample.value.contains(svc::EvdevCode{KEY_LEFTSHIFT})
            || sample.value.contains(svc::EvdevCode{KEY_RIGHTSHIFT}));
}

Ex<proto::ConfStrFileRow> ContentPick::resolve_load_(
    const UiRequest::LoadFile& r,
    const NegotiatedCore& core,
    OwnerIo&
) {
    if (!core.conf_str())
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});

    if (!core.in_scope(r.scope))
        return std::unexpected(r.scope.gen.refusal(Errc::stale, ERR_SITE()));
    const auto row = core.conf_str()->menu_pick(r.item, r.index);
    if (!row)
        return std::unexpected(r.item.refusal(Errc::slot_range, ERR_SITE()));
    return *row;
}

Ex<proto::ConfStrFileRow> ContentPick::resolve_load_(
    const UiRequest::LoadFileByDigit& r,
    const NegotiatedCore& core,
    OwnerIo& io
) {

    if (core.conf_str() && !core.in_scope(r.scope))
        return std::unexpected(r.scope.gen.refusal(Errc::stale, ERR_SITE()));
    const proto::FileSlotHit hit = core.conf_str() ? core.conf_str()->file_slots().load(r.digit)
                                                   : proto::FileSlotHit{};
    if (!hit.entry)
        return std::unexpected(r.digit.slot().refusal(Errc::slot_range, ERR_SITE()));

    if (hit.how == proto::FileSlotMatch::RowZero)
        io.tally.crossed.mgl_row0.add();
    return hit.entry->wire_row();
}

bool ContentPick::replaces_save(const UiRequest::LoadFile& req, const NegotiatedCore& core) {
    if (req.path.empty() || !core.conf_str() || !core.in_scope(req.scope))
        return false;
    const auto row = core.conf_str()->menu_pick(req.item, req.index);
    return row && row->opensave;
}

bool ContentPick::replaces_save(const UiRequest::LoadFileByDigit& req, const NegotiatedCore& core) {
    if (req.path.empty() || !core.conf_str() || !core.in_scope(req.scope))
        return false;
    const proto::FileSlotHit hit = core.conf_str()->file_slots().load(req.digit);
    return hit.entry && hit.entry->opensave;
}

namespace {

constexpr SlotSource slot_source_of(const UiRequest::LoadFile&) noexcept {
    return SlotSource::User;
}

constexpr SlotSource slot_source_of(const UiRequest::LoadFileByDigit&) noexcept {
    return SlotSource::Script;
}

constexpr RefusalNotice refusal_notice_of(const UiRequest::LoadFile&) noexcept {
    return RefusalNotice::Browser;
}

constexpr RefusalNotice refusal_notice_of(const UiRequest::LoadFileByDigit&) noexcept {
    return RefusalNotice::Silent;
}

cores::LoadChoice load_choice_of(const UiRequest::LoadFile& r) noexcept {
    return r.choice;
}

cores::LoadChoice load_choice_of(const UiRequest::LoadFileByDigit&) noexcept {
    return {};
}

constexpr UiRequest::SaveChoice save_choice_of(const UiRequest::LoadFile&) noexcept {
    return UiRequest::SaveChoice::User;
}

constexpr UiRequest::SaveChoice save_choice_of(const UiRequest::LoadFileByDigit& r) noexcept {
    return r.save;
}

}

template <class R>
ContentPick::Out ContentPick::load_file(
    UiRequest::Kind asked,
    const R& req,
    CorrelationTag tag,
    BootRestore restore,
    const cores::tas::RamImageRecipe& ram_image,
    CoreLoading::Phase loading,
    const Around& around,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ContentPick);
    const NegotiatedCore& core = around.core;
    if (req.path.empty())
        return Out{.refuse = Errc::bad_format};

    const auto row = resolve_load_(req, core, io);

    if (!core.core_live())
        return Out{.refuse = Errc::core_load};
    if (!core.conf_str() || restore != BootRestore::None)
        return Out{.refuse = Errc::negotiation};
    if (!row)
        return Out{.refuse = row.error().code};
    auto cr = content_for(*row, req.path.view());
    if (!cr)
        return Out{.refuse = Errc::bad_format};

    if (!CoreLoading::loading(loading) && around.mount_in_flight)
        return Out{.busy = true};
    cr->asked = asked;
    cr->tag = tag;
    cr->notice = refusal_notice_of(req);
    cr->choice = load_choice_of(req);
    const PickedLoad load{
        .content = *cr,
        .opensave = row->opensave,
        .choice = save_choice_of(req),
        .tag = tag,
        .source = slot_source_of(req)
    };
    BeltOrders orders = plan_addons_(*row, req.path.view(), load, ram_image, io);
    if (!picked_load_)
        return Out{.run = load, .orders = std::move(orders)};
    return Out{.orders = std::move(orders)};
}

BeltOrders ContentPick::plan_addons_(
    const proto::ConfStrFileRow& row,
    std::string_view pick,
    const PickedLoad& load,
    const cores::tas::RamImageRecipe& image,
    OwnerIo& io
) {
    AddonSend addons = AddonSend::plan(row.addon, pick, load.content.slot);
    if (image.size() != 0 && !addons.take_image(cores::tas::expand(image))) {
        io.tally.ram_images_declined.add();
        io.events.push(
            Event::RamImageDeclined{.why = Errc::negotiation},
            Event::Head{ERR_SITE(), {}, load.tag}
        );
    }
    if (addons.empty())
        return {};
    if (row.addon_after)
        return BeltOrders{.addons_after = std::move(addons)};
    picked_load_ = load;
    return BeltOrders{.addons = std::move(addons)};
}

std::optional<ContentRequest> ContentPick::content_for(
    const proto::ConfStrFileRow& row,
    std::string_view path
) const {
    TASTY_SEAT_BODY(ContentPick);
    ContentRequest cr{};
    if (!cr.path.assign(path))
        return std::nullopt;
    cr.slot = row.wire_index(path);
    if (const auto member = zip_member_(row, path)) {
        cr.path = *member;
        cr.slot = row.wire_index(member->view());
    }
    cr.load_addr = row.load_addr;
    return cr;
}

ContentPick::After ContentPick::launch_content(
    const ContentRequest& cr,
    CoreLoading::Phase loading,
    const Around& around,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ContentPick);
    if (around.core.owns_loader())
        return perform_content(cr, loading, around, io);
    Armed a = arm_loader(cr, around, io);
    if (a.taken)
        return After{.orders = std::move(a.orders)};
    ContentRequest plain = cr;
    plain.mark = a.mark;
    return perform_content(plain, loading, around, io);
}

bool ContentPick::wants_zip_member(std::string_view path, std::string_view exts) {
    return !exts.empty()
        && svc::asset_name::extension_matches(path, "ZIP")
        && !svc::asset_name::extension_matches(path, exts);
}

std::optional<PathText> ContentPick::bare_zip_member(
    std::string_view path,
    std::string_view exts,
    std::span<const svc::DirEntry> listing
) {
    TASTY_SEAT_BODY(ContentPick);
    if (!wants_zip_member(path, exts))
        return std::nullopt;
    const auto file = std::ranges::find_if(listing, [exts](const svc::DirEntry& e) {
        return !e.is_dir && svc::asset_name::extension_matches(e.name, exts);
    });
    PathText out{};
    if (file == listing.end() || !out.assign(path) || !out.append("/") || !out.append(file->name)) {
        return std::nullopt;
    }
    return out;
}

std::optional<PathText> ContentPick::zip_member_(
    const proto::ConfStrFileRow& row,
    std::string_view path
) const {
    if (!wants_zip_member(path, row.ext))
        return std::nullopt;
    const auto members = vfs_.scan(
        path,
        svc::ScanFilter{.extensions = row.ext, .directories = false}
    );
    if (!members)
        return std::nullopt;
    return bare_zip_member(path, row.ext, *members);
}

ContentPick::After ContentPick::perform_content(
    const ContentRequest& req,
    CoreLoading::Phase loading,
    const Around& around,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ContentPick);
    const NegotiatedCore& core = around.core;
    content_owed_ = ContentOwed{req.asked, req.tag};
    if (req.path.empty())
        return fail_content_(req, Errc::bad_format, io);
    const std::string_view path = req.path.view();
    auto f = vfs_.open(path, svc::OpenMode::ReadWhole);
    auto sz = f ? (*f)->size() : Ex<svc::FileSize>{std::unexpected(f.error())};
    if (!sz)
        return fail_content_(req, sz.error().code, io);
    forecast_(*sz, req.tag, io);

    const auto row = core.load_row();
    const bool derived = row && row->derives_content;
    std::optional<svc::Crc32> derived_key{};
    cores::GameMark mark = req.mark;
    if (derived) {
        auto made = derive_(req, std::move(*f), *sz, core);
        if (!made)
            return fail_content_(req, made.error().code, io);
        derived_key = made->key;
        mark = made->mark;
        f = std::move(made->file);
        auto made_size = (*f)->size();
        if (!made_size)
            return fail_content_(req, made_size.error().code, io);
        sz = std::move(made_size);
    }
    if (req.load_addr != hal::FabricAddr{}) {
        const auto& conf = core.conf_str();
        mark = mark.addressed(conf && conf->declares_cheats());
    }

    const bool off_link = io.lane.granted() && !sz->empty();
    const bool cut = off_link || *sz > FileTxPieces::piece_bytes(core.link_width());

    const bool quiet = !req.whole && (!CoreLoading::loading(loading) || !around.mount_in_flight);
    if (cut && quiet && streams_files_(core)) {

        auto p = FileTxPieces::start(
            std::move(*f),
            *sz,
            req.slot,
            path,
            FileTxStamp{
                .save = req.save,
                .edge = req.edge,
                .companion = req.load_addr == hal::FabricAddr{},
                .key = derived_key,
                .mark = mark
            }
        );
        if (!p)
            return fail_content_(req, p.error().code, io);
        forget_watch();
        return After{.orders = {.pieces = std::move(*p)}};
    }

    if (derived && !quiet && *sz > kDerivedWholeMax)
        return fail_content_(req, Errc::bad_format, io);

    if (derived && sz->empty()) {
        if (!order_empty_bracket_(req, path, io))
            return drop_content_(req, io);
        io.tally.files_loaded.add();
        publish_done_(req.asked, req.tag, io);
        return sent_(req, LoadBelt::Landed{.path = req.path, .key = svc::Crc32{}, .mark = mark});
    }
    auto buf = read_whole(**f, *sz);
    if (!buf)
        return fail_content_(req, buf.error().code, io);
    const std::string_view ext = infra::extension(path);
    const std::uint64_t payload_bytes = buf->size();
    LoadKey key(buf->size());
    key.feed(*buf);
    const svc::Crc32 file_key = derived_key.value_or(key.value());
    const auto id = io.inbox.intern_file_with_save(
        FileIntern{
            .bytes = std::move(*buf),
            .ext = ext,
            .path = path,
            .load_addr = req.load_addr,
            .crc = file_key,
            .edge = req.edge
        },
        req.save
    );
    if (!id)
        return fail_content_(req, id.error().code, io);

    ContentWatch watch{
        .file = std::move(*f),
        .total = payload_bytes,
        .crc = file_key,
        .wire_index = req.slot,
        .edge = req.edge,
        .cut_on_hold = req.save.any()
    };
    if (!watch.path.assign(path))
        watch.file.reset();
    if (!order_content_tx(*id, std::move(watch), io))
        return drop_content_(req, io);
    io.tally.files_loaded.add();
    publish_done_(req.asked, req.tag, io);
    return sent_(req, LoadBelt::Landed{.path = req.path, .key = file_key, .mark = mark});
}

ContentPick::After ContentPick::sent_(const ContentRequest& req, const LoadBelt::Landed& loaded) {
    After after{.loaded = loaded};
    if (req.load_addr == hal::FabricAddr{}) {
        after.companion = req.path;
        after.slot = req.slot;
    }
    return after;
}

cores::LoaderContext ContentPick::loader_context_(const NegotiatedCore& core) {
    TASTY_SEAT_BODY(ContentPick);
    const bool turbo = core.conf_str() && core.conf_str()->declares_turbo();
    return cores::LoaderContext{
        vfs_,
        core.loaded_profile(),
        turbo,
        loader_memo_,
        aperture_,
        infra::OptRef<const proto::StatusCell>{status_cell_},
        core.folders()
    };
}

Ex<ContentPick::Derived> ContentPick::derive_(
    const ContentRequest& req,
    std::unique_ptr<svc::IFile> raw,
    proto::FileSize size,
    const NegotiatedCore& core
) {
    TASTY_SEAT_BODY(ContentPick);
    const auto row = core.load_row();
    if (!row || !row->has_loader())
        return std::unexpected(infra::refused(Errc::core_load));
    auto loader = row->make_loader(loader_context_(core));
    const cores::LoadAsk
        ask{.index = req.slot, .path = req.path.view(), .size = size, .load_addr = req.load_addr};
    auto made = loader->source(ask, std::move(raw));
    if (!made) {
        if (const auto told = CoreNotice::of(loader->notice(), core.conf_scope().gen))
            notices_.publish(*told);
        return std::unexpected(made.error());
    }
    return Derived{
        .file = std::move(*made),
        .key = loader->content_key(),
        .mark = loader->game_mark()
    };
}

bool ContentPick::order_empty_bracket_(
    const ContentRequest& req,
    std::string_view path,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ContentPick);
    auto id = io.inbox.intern_empty_file_with_save(
        FileIntern{.path = path, .edge = req.edge},
        req.save
    );
    if (!id)
        return false;
    return order_content_tx(
        *id,
        ContentWatch{.total = 0, .wire_index = req.slot},
        io,
        proto::LinkOp::FileTxPhase::Empty
    );
}

bool ContentPick::order_content_tx(
    proto::FileId file,
    ContentWatch watch,
    OwnerIo& io,
    proto::LinkOp::FileTxPhase phase
) {
    TASTY_SEAT_BODY(ContentPick);
    watch.act = io.act_keys.next();
    const proto::LinkOp::FileTx op{
        .wire_index = watch.wire_index.fio_byte(),
        .phase = phase,
        .file = file,
        .act = watch.act
    };
    if (!io.inbox.push(op))
        return false;
    last_served_ = false;
    watch_.emplace(std::move(watch));
    return true;
}

bool ContentPick::watch_answered() const noexcept {
    TASTY_SEAT_BODY(ContentPick);
    if (!watch_)
        return false;
    const auto s = ftx_level_cell_.sample();
    return s && s.value.answers(watch_->act);
}

void ContentPick::forget_watch() noexcept {
    TASTY_SEAT_BODY(ContentPick);
    last_served_ = false;
    if (!watch_)
        return;
    watch_.reset();
    tally_.long_wait_drops.add();
}

void ContentPick::hear_saves_(proto::BindGeneration conf_gen, OwnerIo& io) noexcept {
    const auto note = mount_refusal_reader_.take_if_changed(mount_refusals_);
    if (note && svc::is_save_row(note->reason)) {
        loader_memo_.refuse_rows();

        if (note->reason == svc::MountRefusal::SaveNotBackedUp)
            tell_unmounted_(conf_gen, io);
    }
    const auto level = ftx_level_cell_.sample();
    if (!level || level.value.saves_refused == saves_refused_seen_)
        return;
    saves_refused_seen_ = level.value.saves_refused;
    loader_memo_.refuse_boot();
    tell_unmounted_(conf_gen, io);
}

BeltOrders ContentPick::step_watch(RungMask belt, proto::BindGeneration conf_gen, OwnerIo& io) {
    TASTY_SEAT_BODY(ContentPick);
    hear_saves_(conf_gen, io);
    if (!watch_)
        return {};
    const auto s = ftx_level_cell_.sample();
    if (!s || !s.value.answers(watch_->act))
        return {};
    const FileTxLevel& l = s.value;
    if (l.held_act != watch_->act) {

        last_served_ = l.stream_act != watch_->act || l.stream_served;
        watch_.reset();
        return {};
    }

    if (belt.any(kWatchCutters)) {
        forget_watch();
        return {};
    }
    ContentWatch& w = *watch_;
    if (!w.cut_on_hold && w.file) {
        auto p = FileTxPieces::resume(
            std::move(w.file),
            proto::FileSize{w.total},
            w.wire_index,
            w.path.view(),
            w.from + proto::FileSize{l.held_bytes},
            w.crc,
            w.edge
        );
        if (p) {
            tally_.long_wait_resumes.add();
            watch_.reset();
            return BeltOrders{.pieces = std::move(*p)};
        }
    }
    const proto::LinkOp::FileTx cut{
        .wire_index = w.wire_index.fio_byte(),
        .phase = proto::LinkOp::FileTxPhase::Close,
        .total = static_cast<std::uint32_t>(w.total)
    };
    if (!io.inbox.push(cut))
        return {};
    io.tally.files_failed.add();
    tally_.long_wait_refusals.add();
    watch_.reset();
    return {};
}

void ContentPick::watch_last_piece(FileTxPieces& pieces) {
    TASTY_SEAT_BODY(ContentPick);
    if (const auto held = pieces.swapped_saves())
        loader_memo_.hold(*held);
    const FileTxPieces::LastOp l = pieces.last_op();
    ContentWatch w{
        .act = l.act,
        .file = pieces.take_file(),
        .total = pieces.total().file_word<std::uint64_t>(),
        .crc = l.crc,
        .wire_index = pieces.wire_index(),
        .from = l.from,
        .edge = l.edge,
        .cut_on_hold = l.shaped || l.saved
    };
    if (!w.path.assign(pieces.path()))
        w.file.reset();
    last_served_ = false;
    watch_.emplace(std::move(w));
}

ContentPick::Armed ContentPick::arm_loader(
    const ContentRequest& req,
    const Around& around,
    OwnerIo& io,
    std::string_view save,
    proto::FileSize save_bytes
) {
    TASTY_SEAT_BODY(ContentPick);
    const NegotiatedCore& core = around.core;
    const auto row = core.load_row();

    if (row && row->derives_content)
        return {};
    const cores::MakeLoader make = cores::loader_for(row, req.load_addr);
    if (make == nullptr)
        return {};
    const bool own = row && row->has_loader();

    if (own && around.belt.any(kLoaderBusy))
        return Armed{.taken = true, .busy = true};
    if (!own && around.belt.any(kLoaderBusy))
        return fail_arm_(req, Errc::would_block, io);
    hear_saves_(core.conf_scope().gen, io);
    loader_memo_.rows_refused = false;
    content_owed_ = ContentOwed{req.asked, req.tag};
    if (own && cores::walks_romset(row->profile.slots, req.slot.io())) {
        return arm_walk_(req, *row, core, io);
    }
    const cores::CoreProfile& profile = core.loaded_profile();
    const std::string_view path = req.path.view();
    auto f = vfs_.open(path, svc::OpenMode::ReadWhole);
    auto sz = f ? (*f)->size() : Ex<svc::FileSize>{std::unexpected(f.error())};
    if (!sz)
        return fail_arm_(req, sz.error().code, io);
    forecast_(*sz, req.tag, io);
    auto loader = make(loader_context_(core));
    const cores::LoadAsk ask{
        .index = req.slot,
        .path = path,
        .size = *sz,
        .load_addr = req.load_addr,
        .choice = req.choice,
        .picked_only = shift_held_()
    };
    auto plan = loader->plan(ask, status_cell_.sample().value);

    if (!plan && plan.error().code == Errc::choice_needed) {
        choice_refusal_ = std::move(loader);
        return Armed{.taken = true};
    }
    if (!plan) {
        inform_refusal_(req, loader->refusal(), io);
        return fail_arm_(req, plan.error().code, io);
    }
    if (plan->count == 0)
        return fail_arm_(req, Errc::bad_format, io);

    if (plan->count > 1) {
        auto w = LoadWalk::start(std::move(loader), std::move(*plan), profile.windows, req.edge);
        if (!w)
            return fail_arm_(req, w.error().code, io);
        forget_watch();
        return Armed{.taken = true, .orders = {.walk = std::move(*w)}};
    }

    if (plan->swap) {
        const bool unmounted = plan->swap->refused;
        Armed
            a = arm_swap_(req, std::move(*f), *sz, std::move(*plan->swap), loader->game_mark(), io);
        if (unmounted && a.orders.pieces)
            tell_unmounted_(core.conf_scope().gen, io);
        return a;
    }
    const cores::TransferRow& r = plan->rows[0];
    const bool plain = !r.shaped && !r.placed && !r.derived;

    if (plain && r.dest != cores::RowDest::Window)
        return Armed{.mark = loader->game_mark()};

    if (r.derived) {
        auto made = loader->source(ask, std::move(*f));
        sz = made ? (*made)->size() : Ex<svc::FileSize>{std::unexpected(made.error())};
        if (!sz)
            return fail_arm_(req, sz.error().code, io);
        if (sz->empty())
            return fail_arm_(req, Errc::bad_format, io);
        f = std::move(made);
    }
    if (r.dest == cores::RowDest::Window) {
        auto armed = arm_window_row_(r, *f, loader, *sz, req, save, save_bytes, core, io);
        if (armed)
            return std::move(*armed);

        if (plain)
            return Armed{.mark = loader->game_mark()};
    }
    auto p = FileTxPieces::start(
        std::move(*f),
        *sz,
        req.slot,
        path,
        {.edge = req.edge},
        std::move(loader),
        r
    );
    if (!p)
        return fail_arm_(req, p.error().code, io);
    forget_watch();
    return Armed{.taken = true, .orders = {.pieces = std::move(*p)}};
}

ContentPick::Armed ContentPick::arm_swap_(
    const ContentRequest& req,
    std::unique_ptr<svc::IFile> file,
    svc::FileSize size,
    cores::SaveSwap swap,
    const cores::GameMark& mark,
    OwnerIo& io
) {
    auto p = FileTxPieces::start(
        std::move(file),
        size,
        req.slot,
        req.path.view(),
        FileTxStamp{
            .save = req.save,
            .edge = req.edge,
            .companion = req.load_addr == hal::FabricAddr{},
            .mark = mark
        }
    );
    if (!p)
        return fail_arm_(req, p.error().code, io);
    p->arm_swap(std::move(swap));
    forget_watch();
    return Armed{.taken = true, .orders = {.pieces = std::move(*p)}};
}

std::optional<ContentPick::Armed> ContentPick::arm_window_row_(
    const cores::TransferRow& row,
    std::unique_ptr<svc::IFile>& file,
    std::unique_ptr<cores::ILoader>& loader,
    svc::FileSize size,
    const ContentRequest& req,
    std::string_view save,
    proto::FileSize save_bytes,
    const NegotiatedCore& core,
    OwnerIo& io
) {
    const std::uint64_t extent = std::max<std::uint64_t>(
        size.v,
        row.extent.file_word<std::size_t>()
    );
    const auto at = cores::row_address(row, core.loaded_profile().windows, aperture_.fabric_base)
                        .and_then([this](hal::FabricAddr a) { return aperture_.physical_of(a); });
    auto w = at ? LoadWindow<seat_owner::Main>::open(window_map_, aperture_, *at, extent)
                : Ex<LoadWindow<seat_owner::Main>>{std::unexpected(at.error())};
    std::optional<LoadWindow<seat_owner::Main>> mirror{};
    if (w && row.mirror) {
        auto m = aperture_.physical_of(*row.mirror).and_then([&](os::PhysAddr also) {
            return LoadWindow<seat_owner::Main>::open(window_map_, aperture_, also, extent);
        });
        if (m) {
            mirror.emplace(std::move(*m));
        } else {
            w = std::unexpected(m.error());
        }
    }
    if (!w) {
        io.windows.refused(w.error().code);
        io.windows.publish();

        if (row.placed || row.mirror)
            return fail_arm_(req, w.error().code, io);
        return std::nullopt;
    }
    LoadLadder::Job job{
        .loader = std::move(loader),
        .file = std::move(file),
        .total = size.v,
        .wire_index = req.slot,
        .act = io.act_keys.next(),
        .row = row,
        .mirror = std::move(mirror),
        .edge = req.edge,
        .save_bytes = save_bytes
    };
    if (!job.save.assign(save))
        return fail_arm_(req, Errc::bad_format, io);
    auto l = LoadLadder::start(std::move(job), std::move(*w), req.path.view());
    if (!l)
        return fail_arm_(req, l.error().code, io);
    forget_watch();
    return Armed{.taken = true, .orders = {.load = std::move(*l)}};
}

ContentPick::Armed ContentPick::arm_walk_(
    const ContentRequest& req,
    const cores::CoreFactory& row,
    const NegotiatedCore& core,
    OwnerIo& io
) {
    auto loader = row.make_loader(loader_context_(core));
    const cores::LoadAsk ask{
        .index = req.slot,
        .path = req.path.view(),
        .load_addr = req.load_addr,
        .choice = req.choice,
        .sdram_limit = core.sdram_limit()
    };
    auto plan = loader->plan(ask, status_cell_.sample().value);
    auto w = plan
        ? LoadWalk::start(std::move(loader), std::move(*plan), row.profile.windows, req.edge)
        : Ex<LoadWalk>{std::unexpected(plan.error())};
    if (!w)
        return fail_arm_(req, w.error().code, io);
    forget_watch();
    return Armed{.taken = true, .orders = {.walk = std::move(*w)}};
}

template ContentPick::Out ContentPick::load_file(
    UiRequest::Kind,
    const UiRequest::LoadFile&,
    CorrelationTag,
    BootRestore,
    const cores::tas::RamImageRecipe&,
    CoreLoading::Phase,
    const Around&,
    OwnerIo&
);
template ContentPick::Out ContentPick::load_file(
    UiRequest::Kind,
    const UiRequest::LoadFileByDigit&,
    CorrelationTag,
    BootRestore,
    const cores::tas::RamImageRecipe&,
    CoreLoading::Phase,
    const Around&,
    OwnerIo&
);

bool ContentPick::streams_files_(const NegotiatedCore& core) {
    return !core.loaded_profile().no_stream_role;
}

void ContentPick::forecast_(proto::FileSize size, CorrelationTag tag, OwnerIo& io) noexcept {
    if (tag == kUncaused || tag == forecast_tag_)
        return;
    forecast_tag_ = tag;
    const LoadEstimate eta = LoadEstimate::of(size, LoadEstimate::kFileStreamPerMiB);
    io.events.push(Event::LoadForecast{.estimate = eta}, Event::Head{ERR_SITE(), {}, tag});
}

ContentPick::After ContentPick::fail_content_(
    const ContentRequest& req,
    Errc why,
    OwnerIo& io
) noexcept {
    io.tally.files_failed.add();
    publish_refusal_(req, why, io);
    return {};
}

ContentPick::After ContentPick::drop_content_(const ContentRequest& req, OwnerIo& io) noexcept {
    io.tally.op_drops.add();
    publish_refusal_(req, Errc::would_block, io);
    return {};
}

ContentPick::Armed ContentPick::fail_arm_(
    const ContentRequest& req,
    Errc why,
    OwnerIo& io
) noexcept {
    io.tally.files_failed.add();
    publish_refusal_(req, why, io);
    return Armed{.taken = true};
}

void ContentPick::publish_refusal_(const ContentRequest& req, Errc why, OwnerIo& io) noexcept {
    if (req.tag == kUncaused)
        return;
    io.events.push(
        Event::RequestRefused{.which = req.asked, .why = why},
        Event::Head{ERR_SITE(), {}, req.tag}
    );
}

void ContentPick::inform_refusal_(
    const ContentRequest& req,
    cores::PlanRefusal refusal,
    OwnerIo& io
) noexcept {
    switch (refusal) {
        case cores::PlanRefusal::Plain:
            return;
        case cores::PlanRefusal::UnsupportedCartridge:
            break;
    }

    if (req.notice != RefusalNotice::Browser || req.tag == kUncaused)
        return;
    io.events.push(
        Event::InfoRequest{.id = InfoId::UnsupportedCartridge},
        Event::Head{ERR_SITE(), {}, req.tag}
    );
}

void ContentPick::tell_unmounted_(proto::BindGeneration conf_gen, OwnerIo& io) noexcept {
    io.events.push(
        Event::InfoRequest{.id = InfoId::ImageMountFailed, .gen = conf_gen},
        Event::Head{ERR_SITE(), {}, kUncaused}
    );
}

void ContentPick::publish_done_(UiRequest::Kind which, CorrelationTag tag, OwnerIo& io) noexcept {
    if (tag == kUncaused)
        return;
    io.events.push(Event::RequestDone{.which = which}, Event::Head{ERR_SITE(), {}, tag});
}

}
