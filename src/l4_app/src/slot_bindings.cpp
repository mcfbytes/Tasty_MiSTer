// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/slot_bindings.h"

#include "cores/core_profile.h"
#include "cores/slot_servants.h"

#include "infra/prelude.h"
#include "proto/lba_window_row.h"
#include "proto/link/spi_block_decoder.h"

namespace mister::app {

static_assert(std::tuple_size_v<svc::SaveSlotBackends> == SaveImageSource::kSlots);

SlotBindings::SlotBindings(const Wiring& g) noexcept
    : clock_(g.clock),
      cheats_(g.cheats),
      advise_site_(g.advise_site),
      log_lane_(g.log_lane.producer()),
      vfs_(g.vfs),
      storage_life_(g.storage_life),
      disc_backend_(g.disc_backend),
      save_backends_(g.save_backends),
      prefetch_(g.prefetch),
      mount_status_cell_(g.mount_status_cell),
      save_extent_cell_(g.save_extent_cell),
      owed_mount_(mount_status_cell_, g.link_rx),
      owed_save_(make_owed_saves<SaveImageSource::kSlots + 1>(save_extent_cell_, g.link_rx)),
      owed_load_(g.save_load_cell, g.link_rx),
      save_src_(vfs_ ? std::make_unique<SaveImageSource>() : nullptr),
      slots_(
          proto::link::BlockSlots::Wiring{
              .clock = infra::OptRef<const os::IClock>{clock_},
              .channel = g.storage_channel,
              .activity = g.disk_activity,
              .doors = g.slot_desk
          }
      ) {}

ILinkEncoder::Outcome SlotBindings::on(
    const proto::LinkOp::AnnounceMount& a,
    const LinkOpCtx&,
    const MountCtx& mx
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    const proto::SlotIndex si = a.slot;
    if (!si.in_block_slots()) {
        return ILinkEncoder::Outcome::Dropped;
    }

    proto::link::SpiFrame frame{mx.wire.port()};
    if (auto r = announce_.flag_form(frame, a.loaded); !r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SlotBindings::on(
    const proto::LinkOp::BindSlot& a,
    const LinkOpCtx& ctx,
    const MountCtx& mx
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);

    if (owed_load_.awaits(a.slot))
        owed_load_.strand();
    const ILinkEncoder::Outcome bound = bind_slot_(a, ctx, mx);
    if (a.act_gen)
        owe_save_load_(a, bound, ctx.core);
    return bound;
}

void SlotBindings::owe_save_load_(
    const proto::LinkOp::BindSlot& a,
    ILinkEncoder::Outcome bound,
    infra::OptRef<cores::Core> core
) noexcept {
    const proto::FileSize whole = core.has_value() && core->profile().staging.save
        ? core->profile().staging.save->load_bytes
        : proto::FileSize{};
    owed_load_.arm(a.act_gen, a.slot, whole);
    const bool loads = bound == ILinkEncoder::Outcome::Encoded
        && !whole.empty()
        && a.bind == proto::LinkOp::SlotBind::Mount
        && slots_.slot(a.slot).writable;
    if (!loads)
        owed_load_.answer(cores::SaveLoadVerdict::NotLoading);
}

ILinkEncoder::Outcome SlotBindings::bind_slot_(
    const proto::LinkOp::BindSlot& a,
    const LinkOpCtx& ctx,
    const MountCtx& mx
) noexcept {
    const proto::SlotIndex si = a.slot;
    if (!si.in_block_slots()) {
        return ILinkEncoder::Outcome::Dropped;
    }

    bind_core_roles(ctx.core);

    const proto::LinkOp::SlotBind kind = a.bind;
    if (kind == proto::LinkOp::SlotBind::Mount && a.path == proto::FileId{}) {
        return ILinkEncoder::Outcome::Encoded;
    }
    proto::FileSize size{};
    if (a.path != proto::FileId{}) {
        const infra::OptRef<const InternedFile> file = ctx.tx.file(a.path);
        if (!file)
            return ILinkEncoder::Outcome::Dropped;
        size = file->size_bytes;
    }
    const proto::PathId path_id = a.path.path();

    const proto::SlotAttributes attr = attributes_of_(si, ctx.core);
    if (!a.bracketed) {
        if (a.sends_index && kind != proto::LinkOp::SlotBind::MountCd) {
            (void)mx.wire.flush();
            proto::link::SpiFrame frame{mx.wire.port()};
            if (auto r = proto::link::DownloadSession::set_index(frame, a.index_word); !r)
                return ILinkEncoder::Outcome::Dropped;
        }
        if (auto r = apply_bind_slot_(mx.wire.port(), si, kind, size, path_id, attr); !r) {
            return ILinkEncoder::Outcome::Dropped;
        }
        return ILinkEncoder::Outcome::Encoded;
    }

    if (!ctx.core.has_value())
        return ILinkEncoder::Outcome::Dropped;
    const cores::StagingPolicy& staging = ctx.core->profile().staging;
    if (!staging.save || !staging.save->bracket || !ctx.core->staging_core())
        return ILinkEncoder::Outcome::Dropped;
    auto frame = proto::ImageBracket::open(mx.wire, ctx.core->image_sink(), *staging.save->bracket);
    if (!frame)
        return ILinkEncoder::Outcome::Dropped;
    const auto bound = apply_bind_slot_(mx.wire.port(), si, kind, size, path_id, attr);
    const auto closed = frame->end(mx.wire, ctx.core->image_sink());
    if (closed)
        save_bracket_gen_ = save_bracket_gen_.next();
    if (!bound || !closed)
        return ILinkEncoder::Outcome::Dropped;
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SlotBindings::on(
    const proto::LinkOp::BindMount& a,
    const LinkOpCtx& ctx,
    const MountCtx& mx
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    const auto image = SessionBindings::decode_mount(a, ctx.tx);
    if (!image) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return perform_bound_mount_(a, *image, ctx.core, mx);
}

ILinkEncoder::Outcome SlotBindings::on(
    const proto::LinkOp::StageMount& a,
    const LinkOpCtx& ctx,
    const MountCtx& mx
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    const bool slot_mount = ctx.core.has_value() && ctx.core->slot_mount();
    const bool staged = ctx.core.has_value() && ctx.core->staging_core();
    infra::OptRef<const InternedFile> file{};
    if (a.path != proto::FileId{})
        file = ctx.tx.file(a.path);
    const std::string_view path = file ? file->path.view() : std::string_view{};

    const bool parked = slot_mount;
    const std::optional<os::Deadline> quiesce = parked
        ? std::nullopt
        : std::optional<os::Deadline>{os::Deadline::in(clock(), kQuiesceBudget)};

    owed_mount_.arm(a.act_gen, mount_body_(ctx.core), a.slot, path, quiesce);
    if ((!slot_mount && !staged) || (a.path != proto::FileId{} && !file)) {
        owed_mount_.answer(cores::MountVerdict::Failed, mount_body_(ctx.core));
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!parked) {
        prefetch_.request_park();
        return ILinkEncoder::Outcome::Encoded;
    }
    const cores::MountState ms = present_mount_(ctx.core, mx);
    if (ms == cores::MountState::Pending) {

        return ILinkEncoder::Outcome::Encoded;
    }
    after_mount_answer_(ctx.core, mx);
    owed_mount_.answer(
        ms == cores::MountState::Done ? cores::MountVerdict::Done : cores::MountVerdict::Failed,
        mount_body_(ctx.core)
    );
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SlotBindings::on(
    const proto::LinkOp::StageCheats& a,
    const LinkOpCtx& ctx,
    const MountCtx& mx
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    if (!ctx.core.has_value())
        return ILinkEncoder::Outcome::Dropped;
    const infra::OptRef<const InternedFile> file = ctx.tx.file(a.path);
    if (!file)
        return ILinkEncoder::Outcome::Dropped;
    TxDigest loaded{};
    loaded.gen = mx.bindings.generation();
    loaded.kind = TxDigest::Kind::Mount;
    loaded.same_game = a.same_game;
    (void)loaded.path.assign(file->path.view());
    cheats_.content_loaded(mx.wire, *ctx.core, loaded);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SlotBindings::misrouted(
    const proto::LinkOp&,
    const LinkOpCtx&,
    const MountCtx& mx
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    mx.tally.link_op_misrouted.add();
    return ILinkEncoder::Outcome::Dropped;
}

void SlotBindings::settle(infra::OptRef<cores::Core> core, const MountCtx& mx) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    settle_save_binds_(core);
    tell_save_refusals_(core, mx);
    settle_save_load_();
    settle_stage_mount_(core, mx);
}

void SlotBindings::show_doors(infra::OptRef<cores::Core> core) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    if (!slots_.doors_bound())
        return;
    CoreBlockRoles roles = block_roles(core);
    slots_.show_doors(roles, moving_(core));
}

proto::BlockSlotMask SlotBindings::moving_(infra::OptRef<cores::Core> core) const noexcept {
    proto::BlockSlotMask out{};
    if (owed_mount_.owed() && core.has_value() && core->block_server())
        out = out.with(core->profile().staging.disc_slot.block_slot());
    if (save_src_ == nullptr)
        return out;
    for (unsigned i = 0; i < SaveImageSource::kSlots; ++i) {
        const proto::SlotIndex si = proto::SlotIndex::truncating(i);
        if (save_src_->attach_state(si) == SaveImageSource::Attach::Attaching)
            out = out.with(si);
    }
    return out;
}

void SlotBindings::settle_slot_mount(infra::OptRef<cores::Core> core, const MountCtx& mx) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    if (core.has_value() && core->slot_mount())
        settle_stage_mount_(core, mx);
}

void SlotBindings::drop_bindings() noexcept {
    TASTY_SEAT_BODY(SlotBindings);

    owed_mount_.strand();
    for (OwedSaveBind& owed : owed_save_)
        owed.strand();
    owed_load_.strand();

    channel_slots_ = {};
    resident_ = {};
    slots_.reset_all();

    release_save_slots_();
    if (save_src_ != nullptr)
        save_src_->unbind_all();
}

void SlotBindings::note_drop_park(const MountCtx& mx) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    prefetch_.request_park();
    if (!prefetch_.park_acked()) {
        mx.tally.last_error = Error{Errc::would_block, ERR_SITE(), 0};
        ++tally_.prefetch_park_deferrals;
    }
}

void SlotBindings::forget_channel_borrows() noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    channel_borrows_ = {};
}

infra::OptRef<svc::IStorageBackend> SlotBindings::servant_of_(
    infra::OptRef<cores::Core> core,
    proto::SlotIndex slot
) noexcept {
    if (!core.has_value())
        return {};
    const auto servants = core->slot_servants();
    return servants ? servants->servant(slot) : infra::OptRef<svc::IStorageBackend>{};
}

CoreBlockRoles SlotBindings::block_roles(infra::OptRef<cores::Core> core) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    return CoreBlockRoles{core, session_source_()};
}

void SlotBindings::install_completions(infra::OptRef<cores::Core> core) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    CoreBlockRoles roles = block_roles(core);
    (void)slots_.install_completions(roles);
}

infra::OptRef<proto::IImageSource> SlotBindings::session_source_() noexcept {
    return save_src_ ? infra::OptRef<proto::IImageSource>{*save_src_}
                     : infra::OptRef<proto::IImageSource>{};
}

infra::OptRef<proto::IImageSource> SlotBindings::descriptor_of_(
    proto::SlotIndex slot,
    infra::OptRef<cores::Core> core
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    CoreBlockRoles roles = block_roles(core);
    return roles.resolve(slots_.server(slot)).source();
}

proto::SlotAttributes SlotBindings::attributes_of_(
    proto::SlotIndex slot,
    infra::OptRef<cores::Core> core
) noexcept {
    const infra::OptRef<proto::IImageSource> by = descriptor_of_(slot, core);
    return by ? by->attributes(slot) : proto::SlotAttributes{};
}

namespace {

[[nodiscard]] bool has_live_window(const cores::CoreProfile& p, proto::SlotIndex slot) noexcept {
    for (const proto::LbaWindowRow& row : p.lba_windows)
        if (row.slot == slot && row.policy == proto::WindowPolicy::Live)
            return true;
    return false;
}

}

void SlotBindings::bind_window_slots_(infra::OptRef<cores::Core> core) noexcept {
    resident_ = {};
    for (std::uint8_t i = 0; i < proto::kBlockSlots; ++i) {
        const proto::SlotIndex si{i};
        if (slots_.server(si) != proto::SlotServer::Session)
            continue;
        const bool served = servant_of_(core, si).has_value();
        const proto::BlockRule rule = served
            ? proto::BlockRule::windows(core->profile().lba_windows)
            : proto::BlockRule{};
        if (slots_.block_rule(si) != rule)
            slots_.bind_server(si, proto::SlotServer::Session, rule);
        if (served && has_live_window(core->profile(), si))
            resident_ = resident_.with(si);
    }
}

void SlotBindings::rest_servant_(proto::SlotIndex si, infra::OptRef<cores::Core> core) noexcept {
    using Attach = SaveImageSource::Attach;
    if (save_src_ == nullptr || !resident_.contains(si))
        return;
    if (save_src_->attach_state(si) != Attach::Detached)
        return;
    const auto servant = servant_of_(core, si);

    if (!servant
        || !slots_.quiet(proto::BlockSlotMask{}.with(si))
        || !storage_life_.stage_backend(si, *servant, {}, {}))
        return;
    save_src_->note_detached(si);
    channel_borrows_ = channel_borrows_.with(si);
    slots_.change_disc(si);
    if (!slots_.submit_attach(si, proto::MountClass::Image, save_src_->request_tag(si))) {
        ++tally_.stage_refusals;
        (void)storage_life_.release_slot(si);
        return;
    }
    save_src_->mark(si, Attach::Attaching);
}

void SlotBindings::empty_servant_(proto::SlotIndex si, infra::OptRef<cores::Core> core) noexcept {
    using Attach = SaveImageSource::Attach;
    if (save_src_ == nullptr || save_src_->path_of(si).empty())
        return;

    if (save_src_->attach_state(si) != Attach::Attached || save_src_->close_owed(si)) {
        begin_detach_(si);
        return;
    }
    if (slots_.slot_busy(si))
        return;
    save_src_->note_detached(si);
    rest_servant_(si, core);
}

void SlotBindings::bind_core_roles(infra::OptRef<cores::Core> core) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    bind_window_slots_(core);
    if (!core.has_value())
        return;
    for (std::uint8_t i = 0; i < proto::kBlockSlots; ++i)
        rest_servant_(proto::SlotIndex{i}, core);
    const proto::SlotIndex slot = core->profile().staging.disc_slot.block_slot();

    if (slots_.server(slot) == proto::SlotServer::CoreDescriptor)
        return;
    if (const auto served = core->block_server()) {

        slots_.bind_server(slot, proto::SlotServer::CoreBlock, served->block_rule(slot));
    } else if (slots_.server(slot) == proto::SlotServer::CoreBlock) {

        slots_.bind_server(slot, proto::SlotServer::Session);
    }
}

[[nodiscard]] Ex<void> SlotBindings::apply_bind_slot(
    hal::ISpiTransport& link,
    proto::SlotIndex slot,
    proto::LinkOp::SlotBind kind,
    proto::FileSize size,
    proto::PathId path_id,
    infra::OptRef<cores::Core> core
) {
    TASTY_SEAT_BODY(SlotBindings);
    return apply_bind_slot_(link, slot, kind, size, path_id, attributes_of_(slot, core));
}

[[nodiscard]] Ex<SlotBindings::SaveBind> SlotBindings::bind_save_(
    proto::SlotIndex si,
    std::string_view path,
    bool manual,
    infra::OptRef<cores::Core> core
) {
    TASTY_SEAT_BODY(SlotBindings);
    if (save_src_ == nullptr || path.empty())
        return SaveBind::Ready;
    using Attach = SaveImageSource::Attach;
    switch (save_src_->attach_state(si)) {
        case Attach::Attached:
            if (save_src_->path_of(si) == path
                && save_src_->manual(si) == manual
                && !save_src_->close_owed(si))
                return SaveBind::Ready;

            if (resident_.contains(si) && !save_src_->close_owed(si)) {
                if (slots_.slot_busy(si))
                    return SaveBind::Declined;
                save_src_->note_detached(si);
                break;
            }
            begin_detach_(si);
            return SaveBind::Declined;
        case Attach::Attaching:
        case Attach::Detaching:

            return SaveBind::Declined;
        case Attach::Detached:
            break;
    }

    const svc::BlankSaveSpec blank = core.has_value() ? core->profile().blank_save
                                                      : svc::BlankSaveSpec{};
    if (!save_src_->bind(si, path, manual, blank)) {
        return std::unexpected(si.refusal(Errc::bad_format, ERR_SITE()));
    }

    const auto servant = servant_of_(core, si);
    const auto backend = servant ? servant : save_backend_(si);
    if (!backend)
        return std::unexpected(si.refusal(Errc::slot_range, ERR_SITE()));

    const infra::OptRef<const svc::BlankSaveSpec> blank_spec = core.has_value()
        ? infra::OptRef<const svc::BlankSaveSpec>{core->profile().blank_save}
        : infra::OptRef<const svc::BlankSaveSpec>{};

    const std::span<const svc::DiskFormatRow> formats = manual && core.has_value()
        ? cores::disk_formats_of(core->named_profile(), si.io_index())
        : std::span<const svc::DiskFormatRow>{};
    const bool staged = formats.empty()
        ? storage_life_.stage_backend(si, *backend, save_src_->order(si), blank_spec)
        : storage_life_.stage_image(si, *backend, save_src_->order(si), formats);
    if (!staged)
        return SaveBind::Declined;

    if (servant)
        channel_borrows_ = channel_borrows_.with(si);

    slots_.change_disc(si);

    if (!slots_.submit_attach(si, save_src_->attributes(si).mount, save_src_->request_tag(si))) {
        ++tally_.stage_refusals;
        save_src_->note_attached(si, false, proto::FileSize{});
        return SaveBind::Ready;
    }
    save_src_->mark(si, Attach::Attaching);
    return SaveBind::Waiting;
}

infra::OptRef<svc::IStorageBackend> SlotBindings::save_backend_(proto::SlotIndex si) noexcept {
    if (!SaveImageSource::holds(si))
        return {};
    return infra::OptRef<svc::IStorageBackend>{infra::at_index(save_backends_, si)};
}

proto::FileSize SlotBindings::save_extent_of_(proto::SlotIndex slot) const noexcept {
    return save_src_ == nullptr ? proto::FileSize{} : save_src_->size_of(slot);
}

void SlotBindings::begin_detach_(proto::SlotIndex si) noexcept {
    using Attach = SaveImageSource::Attach;
    if (save_src_ == nullptr)
        return;
    const Attach state = save_src_->attach_state(si);
    if (state != Attach::Attached && state != Attach::Attaching)
        return;

    if (state == Attach::Attaching) {
        save_src_->owe_close(si);
        return;
    }

    if (!slots_.submit_detach(si, save_src_->request_tag(si))) {
        ++tally_.stage_refusals;
        return;
    }
    save_src_->mark(si, Attach::Detaching);
}

void SlotBindings::release_save_slots_() noexcept {
    for (unsigned i = 0; i < SaveImageSource::kSlots; ++i) {
        begin_detach_(proto::SlotIndex::truncating(i));
    }
}

ILinkEncoder::Outcome SlotBindings::perform_bound_mount_(
    const proto::LinkOp::BindMount& bm,
    const std::optional<SessionBindings::Mount>& image,
    infra::OptRef<cores::Core> core,
    const MountCtx& mx
) {
    if (!bm.perform)
        return ILinkEncoder::Outcome::Encoded;
    if (!core.has_value()) {
        mx.machine.advise(
            Event::InfoRequest{.id = InfoId::ImageMountFailed, .gen = mx.bindings.generation()},
            advise_site_
        );
        return ILinkEncoder::Outcome::Dropped;
    }
    Ex<void> r{};
    if (bm.image == proto::FileId{}) {
        r = core->mount(mx.wire, bm.index, cores::MountedPath{});
    } else if (image.has_value()) {
        r = core->mount(
            mx.wire,
            bm.index,
            cores::MountedPath{image->path.view(), image->size_bytes}
        );
    } else {
        r = std::unexpected(bm.index.block_slot().refusal(Errc::not_found, ERR_SITE()));
    }
    if (!r) {

        mx.tally.last_error = r.error();
        mx.machine.advise(
            Event::InfoRequest{.id = InfoId::ImageMountFailed, .gen = mx.bindings.generation()},
            advise_site_
        );
    }
    mx.options.publish_option_table(core);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SlotBindings::on(
    const proto::LinkOp::AttachSave& a,
    const LinkOpCtx& ctx,
    const MountCtx&
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    return owed_save_bind_(true, a.slot, a.act, a.path, a.manual, ctx.tx, ctx.core);
}

ILinkEncoder::Outcome SlotBindings::on(
    const proto::LinkOp::DetachSave& a,
    const LinkOpCtx& ctx,
    const MountCtx&
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    return owed_save_bind_(false, a.slot, a.act, proto::FileId{}, false, ctx.tx, ctx.core);
}

OwedSaveBind& SlotBindings::owed_of_(proto::SlotIndex slot) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    return owed_save_[SaveImageSource::holds(slot) ? slot.index() : kOffSlot];
}

ILinkEncoder::Outcome SlotBindings::owed_save_bind_(
    bool attach,
    proto::SlotIndex slot,
    proto::ActKey act,
    proto::FileId path,
    bool manual,
    const ILinkTxReader& inbox,
    infra::OptRef<cores::Core> core
) noexcept {
    OwedSaveBind& owed = owed_of_(slot);

    owed.arm(act, save_body_(proto::FileSize{}));
    if (!attach) {
        const bool resident = resident_.contains(slot);
        if (resident)
            empty_servant_(slot, core);
        else
            begin_detach_(slot);

        const bool refused = save_src_ != nullptr
            && save_src_->attach_state(slot) == SaveImageSource::Attach::Attached
            && !(resident && save_src_->path_of(slot).empty());
        owed.answer(
            refused ? cores::SaveVerdict::Declined : cores::SaveVerdict::Known,
            save_body_(proto::FileSize{})
        );
        return ILinkEncoder::Outcome::Encoded;
    }
    const infra::OptRef<const InternedFile> file = inbox.file(path);
    if (!file) {
        owed.answer(cores::SaveVerdict::Declined, save_body_(proto::FileSize{}));
        return ILinkEncoder::Outcome::Dropped;
    }
    auto bound = bind_save_(slot, file->path.view(), manual, core);
    if (!bound) {
        owed.answer(cores::SaveVerdict::Declined, save_body_(proto::FileSize{}));
        return ILinkEncoder::Outcome::Dropped;
    }
    switch (*bound) {
        case SaveBind::Ready:
            owed.answer(
                cores::SaveVerdict::Known,
                save_body_(save_extent_of_(slot), save_src_ != nullptr && save_src_->exists(slot))
            );
            break;
        case SaveBind::Waiting:
            break;
        case SaveBind::Declined:
            owed.answer(cores::SaveVerdict::Declined, save_body_(proto::FileSize{}));
            break;
    }
    return ILinkEncoder::Outcome::Encoded;
}

void SlotBindings::settle_save_binds_(infra::OptRef<cores::Core> core) noexcept {
    if (save_src_ == nullptr)
        return;
    using Attach = SaveImageSource::Attach;
    for (unsigned i = 0; i < SaveImageSource::kSlots; ++i) {
        const proto::SlotIndex si = proto::SlotIndex::truncating(i);

        if (save_src_->close_owed(si) && save_src_->attach_state(si) == Attach::Attached)
            begin_detach_(si);
        const Attach state = save_src_->attach_state(si);
        if (state == Attach::Attaching)
            continue;
        if (owed_save_[i].owed()) {

            const bool known = state == Attach::Attached;
            owed_save_[i].answer(
                known ? cores::SaveVerdict::Known : cores::SaveVerdict::Declined,
                save_body_(
                    known ? save_extent_of_(si) : proto::FileSize{},
                    known && save_src_->exists(si)
                )
            );
        }

        rest_servant_(si, core);
    }
}

void SlotBindings::tell_save_refusals_(
    infra::OptRef<cores::Core> core,
    const MountCtx& mx
) noexcept {
    if (!core.has_value())
        return;
    const infra::OptRef<cores::ISaveChannel> channel = core->save_channel();
    if (!channel)
        return;
    const infra::Tally now = channel->open_failures();
    if (now == told_open_failures_)
        return;
    told_open_failures_ = now;
    if (now == infra::Tally{})
        return;
    mx.machine.advise(
        Event::InfoRequest{.id = InfoId::ImageMountFailed, .gen = mx.bindings.generation()},
        advise_site_
    );
}

void SlotBindings::settle_save_load_() noexcept {
    if (owed_load_.owed())
        owed_load_.note_read(slots_.read_run(owed_load_.slot()));
}

void SlotBindings::settle_stage_mount_(
    infra::OptRef<cores::Core> core,
    const MountCtx& mx
) noexcept {
    if (!owed_mount_.owed())
        return;

    if (!owed_mount_.parked()) {
        if (!prefetch_.park_acked()) {
            if (!owed_mount_.quiesce()->expired(clock())) {
                ++tally_.prefetch_park_deferrals;
                return;
            }

            mx.tally.last_error = Error{Errc::timeout, ERR_SITE(), 0};
            ++tally_.prefetch_park_timeouts;
        }
        owed_mount_.mark_parked();
    }
    const cores::MountState ms = present_mount_(core, mx);
    if (ms == cores::MountState::Pending)
        return;
    after_mount_answer_(core, mx);
    owed_mount_.answer(
        ms == cores::MountState::Done ? cores::MountVerdict::Done : cores::MountVerdict::Failed,
        mount_body_(core)
    );
}

cores::MountState SlotBindings::disc_backend_ready_(
    infra::OptRef<cores::Core> core,
    proto::SlotIndex disc,
    const MountCtx& mx
) noexcept {
    TASTY_SEAT_BODY(SlotBindings);
    if (!core.has_value())
        return cores::MountState::Failed;
    if (channel_borrows_.contains(disc))
        return cores::MountState::Done;
    if (!storage_life_.stage_backend(disc, disc_backend_, {}, {}))
        return cores::MountState::Pending;
    const infra::OptRef<proto::IImageSource> by = descriptor_of_(disc, core);
    const proto::MountClass mount = by ? by->attributes(disc).mount : proto::SlotAttributes{}.mount;
    const proto::ImageTag tag = by ? by->request_tag(disc) : proto::ImageTag{};
    if (!slots_.submit_attach(disc, mount, tag)) {
        if (!storage_life_.release_slot(disc)) {
            ++tally_.stage_refusals;
            mx.tally.last_error = disc.refusal(Errc::core_load, ERR_SITE());
            return cores::MountState::Failed;
        }
        ++tally_.stage_refusals;
        return cores::MountState::Pending;
    }
    channel_borrows_ = channel_borrows_.with(disc);
    return cores::MountState::Done;
}

cores::MountState SlotBindings::present_mount_(
    infra::OptRef<cores::Core> core,
    const MountCtx& mx
) noexcept {
    if (!core.has_value())
        return cores::MountState::Failed;
    if (const auto sm = core->slot_mount())
        return sm->mount_slot(mx.wire, owed_mount_.slot(), owed_mount_.path());
    const auto cd = core->staging_core();
    if (!cd)
        return cores::MountState::Failed;

    if (core->block_server()) {
        const proto::SlotIndex disc = core->profile().staging.disc_slot.block_slot();

        if (!slots_.quiet(proto::BlockSlotMask{}.with(disc)))
            return cores::MountState::Pending;
        slots_.change_disc(disc);
        const cores::MountState ready = disc_backend_ready_(core, disc, mx);
        if (ready != cores::MountState::Done)
            return ready;
    }
    const Ex<cores::MountState> got = cd->mount_disc(mx.wire, owed_mount_.path());
    if (!got)
        mx.tally.last_error = got.error();
    return got.value_or(cores::MountState::Failed);
}

void SlotBindings::after_mount_answer_(
    infra::OptRef<cores::Core> core,
    const MountCtx& mx
) noexcept {
    mx.options.publish_option_table(core);
}

cores::MountStatus SlotBindings::mount_body_(infra::OptRef<cores::Core> core) noexcept {
    cores::MountStatus body{};
    const auto cd = core.has_value() ? core->staging_core() : infra::OptRef<cores::IStagingCore>{};
    if (cd)
        body.plan = cd->stage_plan();
    return body;
}

cores::SaveExtent SlotBindings::save_body_(proto::FileSize size_bytes, bool exists) noexcept {
    cores::SaveExtent body{};
    body.size_bytes = size_bytes;
    body.exists = exists;
    return body;
}

[[nodiscard]] Ex<void> SlotBindings::apply_bind_slot_(
    hal::ISpiTransport& link,
    proto::SlotIndex slot,
    proto::LinkOp::SlotBind kind,
    proto::FileSize size,
    proto::PathId path_id,
    proto::SlotAttributes attr
) {
    switch (kind) {
        case proto::LinkOp::SlotBind::Mount:
            return slots_.mount(link, slot, size, path_id, attr);
        case proto::LinkOp::SlotBind::Unmount:
            return slots_.unmount(link, slot);
        case proto::LinkOp::SlotBind::MountCd:
            return announce_disc_(link, slot, size, attr);
        case proto::LinkOp::SlotBind::Announce:
            return slots_.announce_bare(link, slot);
    }
    return std::unexpected(Error{Errc::bad_format, ERR_SITE(), proto::LinkOp::detail(kind)});
}

[[nodiscard]] Ex<void> SlotBindings::announce_disc_(
    hal::ISpiTransport& link,
    proto::SlotIndex slot,
    proto::FileSize size,
    proto::SlotAttributes attr
) {
    proto::link::SpiFrame frame{link};
    return announce_.mount_disc(slots_, frame, slot, size, attr);
}

void SlotBindings::mount_save_channel(
    hal::ISpiTransport& link,
    cores::ISaveChannel& channel,
    proto::BlockSlotMask poisoned,
    bool remounts_saves,
    SessionTally& tally
) {
    TASTY_SEAT_BODY(SlotBindings);
    if (!vfs_ || !remounts_saves)
        return;
    const auto plan = channel.mount_plan();
    if (!plan)
        return;
    const proto::BlockSlotMask previous = channel_slots_;
    unmount_save_channel(link);

    for (const auto& m : plan->mounts()) {
        if (!m)
            tally.last_error = m.error();
    }
    release_channel_slots_(previous, plan->claimed());

    using Part = cores::ISaveChannel::OrderPart;
    Part part = Part::RowAndPlan;
    for (const auto& m : plan->mounts()) {
        if (!m)
            continue;
        const proto::SlotIndex si = m->slot();

        if (slots_.server(si) == proto::SlotServer::CoreBlock) {
            ++tally_.save_mount_collisions;
            tally.last_error = si.refusal(Errc::busy, ERR_SITE());
            continue;
        }

        if (poisoned.contains(si)) {
            ++tally_.stage_refusals;
            tally.last_error = si.refusal(Errc::would_block, ERR_SITE());
            continue;
        }
        const auto port = channel.backend();
        const bool staged = port
            && storage_life_.stage_backend(si, *port, channel.compose_order(m->row, part), {});
        if (staged)
            channel_borrows_ = channel_borrows_.with(si);
        if (!staged
            || !slots_
                    .submit_attach(si, attributes_of_(si, {}).mount, save_src_->request_tag(si))) {
            ++tally_.stage_refusals;
            channel.descriptor().note_attached(si, false, proto::FileSize{});
            if (staged)
                release_channel_slot_(si);

            continue;
        }
        part = Part::RowOnly;

        slots_.bind_server(si, proto::SlotServer::CoreDescriptor);
        if (auto r = apply_bind_slot_(
                link,
                si,
                proto::LinkOp::SlotBind::Mount,
                m->size,
                proto::PathId{0},
                channel.descriptor().attributes(si)
            );
            !r) {
            slots_.bind_server(si, proto::SlotServer::Session);
            tally.last_error = r.error();
            continue;
        }
        channel_slots_ = channel_slots_.with(si);
        log_lane_.push(LogRec::Mount{.slot = si}, log_stamp(log_now()));
    }
}

void SlotBindings::unmount_save_channel(hal::ISpiTransport& link) {
    for (std::uint8_t i = 0; i < proto::kBlockSlots; ++i) {
        const proto::SlotIndex si{i};
        if (!channel_slots_.contains(si))
            continue;
        slots_.bind_server(si, proto::SlotServer::Session);
        if (auto r = apply_bind_slot_(
                link,
                si,
                proto::LinkOp::SlotBind::Unmount,
                proto::FileSize{},
                proto::PathId{},
                proto::SlotAttributes{}
            );
            r)
            log_lane_.push(LogRec::Unmount{.slot = si}, log_stamp(log_now()));
    }
    channel_slots_ = {};
}

void SlotBindings::release_channel_slots_(
    proto::BlockSlotMask mask,
    proto::BlockSlotMask kept
) noexcept {

    install_completions({});
    for (std::uint8_t i = 0; i < proto::kBlockSlots; ++i) {
        const proto::SlotIndex si = proto::SlotIndex::truncating(i);
        if (!mask.contains(si))
            continue;
        if (!kept.contains(si)) {
            if (!slots_.submit_detach(si, save_src_->request_tag(si)))
                ++tally_.stage_refusals;
            continue;
        }
        release_channel_slot_(si);
    }
}

void SlotBindings::release_channel_slot_(proto::SlotIndex si) noexcept {
    if (storage_life_.release_slot(si)) {
        channel_borrows_ = channel_borrows_.without(si);
    } else {
        ++tally_.channel_release_refusals;
    }
}

}
