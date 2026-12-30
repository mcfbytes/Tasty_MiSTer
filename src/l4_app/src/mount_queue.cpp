// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mount_queue.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/event.h"
#include "app/machine_servant.h"
#include "app/negotiated_core.h"
#include "app/owner_io.h"
#include "app/owner_ladder.h"
#include "app/remembered_path.h"
#include "app/rung_host.h"
#include "app/slot_shelf.h"
#include "cores/core_profile.h"
#include "cores/host_policy.h"
#include "cores/loader_memo.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "proto/conf_str.h"
#include "svc/card_dirs.h"
#include "svc/games_home.h"
#include "svc/gcr_caps.h"
#include "svc/mounted_caps.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr std::size_t kExtChars = 3;
constexpr proto::FileSize kDefaultImageMax{64u * 1024u};

}

MountQueue::MountQueue(const Wiring& w) noexcept
    : vfs_(w.vfs),
      card_(w.vfs),
      refusals_(w.refusals),
      clock_(w.clock),
      window_map_(w.window_map),
      aperture_(w.aperture) {}

bool MountQueue::start_mounts_live_() const noexcept {
    return !start_mounts_.empty()
        || !boot_images_.empty()
        || (save_mount_ && save_mount_->start)
        || start_pick_ladder_;
}

bool MountQueue::mount_busy_(const OwnerLadder& ladder) const noexcept {
    return ladder.live() || save_mount_.has_value();
}

void MountQueue::on_mount_image(const Lends& to, const MountAsk& ask) {
    TASTY_SEAT_BODY(MountQueue);
    const bool tx = to.content_tx_live;
    if (mount_busy_(to.ladder) || tx) {
        if (held_mount_.has_value() && (to.ladder.start_armed() || start_mounts_live_())) {

            publish_refusal_(to.acts.io(), ask.which, Errc::would_block, ask.tag);
            return;
        }
        if (held_mount_.has_value()) {
            tally_.mounts_refused.add();
            publish_refusal_(to.acts.io(), ask.which, Errc::negotiation, ask.tag);
            return;
        }
        held_mount_ = ask;
        tally_.mounts_held.add();
        tx_deferred_ = tx_deferred_ || tx;
        return;
    }
    arm_mount(to, ask);
}

void MountQueue::arm_mount(const Lends& to, const MountAsk& ask) {
    TASTY_SEAT_BODY(MountQueue);
    if (to.core.core_name().empty()) {
        tally_.mounts_refused.add();
        publish_refusal_(to.acts.io(), ask.which, Errc::core_load, ask.tag);
        return;
    }
    const auto row = to.core.load_row();
    const cores::SlotRole role = row ? cores::role_of(row->profile, ask.index)
                                     : cores::SlotRole::Image;
    if (role == cores::SlotRole::Disc || role == cores::SlotRole::Ladder) {
        arm_ladder_(to, ask, *row);
        return;
    }
    if (role == cores::SlotRole::Servant) {
        arm_servant_mount_(to, ask);
        return;
    }
    const cores::CoreProfile& p = to.core.loaded_profile();
    const bool serviced = cores::mounts_via_slot_service(p.slots, ask.index);
    if (cores::slot_service_serves(cores::role_of(p, ask.index)) || serviced) {
        tally_.mounts_armed.add();
        const cores::StagingPolicy& sp = p.staging;
        const bool framed = sp.save && sp.save->bracket && sp.save->slot == ask.index;
        MountAsk routed = ask;
        if (!framed && !routed.index_word && ask.servant == MountAsk::Servant::None)
            routed.index_word = ask.shown_word
                ? ask.shown_word
                : pick_index_word_(to.core, ask.index, ask.path.view());
        const std::chrono::milliseconds quiet = cores::swap_quiet_of(p.slots, ask.index);
        const auto old = mounted_.find(ask.index.block_slot());
        const bool drive_rests = cores::mirror_of(p.slots, ask.index).has_value()
            && old
            && old->opened;
        save_mount_.emplace(
            SaveMount{
                .ask = routed,
                .due = os::Deadline::in(clock_, kSaveMountBound),
                .bracketed = framed,
                .class_follows = serviced,
                .quiet = quiet,
                .quiet_from = os::Deadline::in(clock_, quiet),
                .drive_rests = drive_rests,
                .drive_from = os::Deadline::in(clock_, kDriveHold)
            }
        );
        return;
    }
    arm_plain_mount_(to, ask);
}

std::optional<proto::FioIndexByte> MountQueue::pick_index_word_(
    const NegotiatedCore& core,
    proto::IoIndex index,
    std::string_view path
) {
    if (!core.conf_str())
        return std::nullopt;
    const proto::ConfStrEntry* row = nullptr;
    for (const proto::ConfStrEntry& e : core.conf_str()->file_slots().rows())
        if (e.file_row() == proto::FileRowId::mount(index))
            row = &e;
    if (row == nullptr)
        return std::nullopt;
    const MenuEntry entry{static_cast<std::uint8_t>(row->selentry + 1)};
    return entry.word(proto::ext_subindex(path, row->ext));
}

void MountQueue::arm_ladder_(const Lends& to, const MountAsk& ask, const cores::CoreFactory& row) {
    if (!to.ladder.arm(ask, row, to.core.folders(), to.acts.io().tally)) {
        publish_refusal_(to.acts.io(), ask.which, Errc::core_load, ask.tag);
        tally_.mounts_refused.add();
        return;
    }
    tally_.mounts_armed.add();
    before_ladder_.reset();
    if (ask.servant != MountAsk::Servant::None)
        return;
    const SlotOccupancy rows = to.slots.holdings();
    if (const auto held = rows.holding(proto::FileRowId::mount(ask.index)))
        before_ladder_ = *held;
    to.slots.settle(ask, !ask.path.empty(), to.core.remembered_stem());
}

void MountQueue::arm_servant_mount_(const Lends& to, const MountAsk& ask) {

    if (!to.machine.present()) {
        tally_.mounts_refused.add();
        publish_refusal_(to.acts.io(), ask.which, Errc::core_load, ask.tag);
        return;
    }
    to.machine.mounted(ask.index, ask.path, to.acts.io());
    to.machine.step(to.acts.io());

    if (!ask.path.empty() && cores::boots_past_bays(to.core.loaded_profile().host, ask.index))
        to.memo.first_cart = {};
    tally_.mounts_armed.add();
    publish_done_(to.acts.io(), ask.which, ask.tag);
    to.slots.settle(ask, !ask.path.empty(), to.core.remembered_stem());
}

void MountQueue::arm_plain_mount_(const Lends& to, const MountAsk& ask) {
    const std::string_view path = ask.path.view();
    proto::LinkOp::BindMount op{.index = ask.index, .perform = true};
    if (!path.empty()) {
        proto::FileSize size{};
        if (auto f = card_.open(path, svc::OpenMode::ReadWrite)) {
            if (auto sz = (*f)->size())
                size = *sz;
        }
        const auto id = to.acts.io().inbox.intern_file_path(path, size);
        if (!id) {

            to.acts.io().tally.files_failed.add();
            tally_.mounts_refused.add();
            to.acts.io().events.push(
                Event::InfoRequest{.id = InfoId::ImageMountFailed, .gen = to.core.conf_scope().gen},
                Event::Head{ERR_SITE(), {}, ask.tag}
            );
            return;
        }
        op.image = *id;
        to.acts.io().tally.images_sized.add();
    }
    tally_.mounts_armed.add();
    if (!to.acts.order(op)) {

        publish_refusal_(to.acts.io(), ask.which, Errc::would_block, ask.tag);
        return;
    }
    publish_done_(to.acts.io(), ask.which, ask.tag);
    if (ask.servant == MountAsk::Servant::None)
        to.slots.settle(ask, !path.empty(), to.core.remembered_stem());
}

std::optional<MountQueue::LoadDue> MountQueue::step_save_mount(const Lends& to) {
    TASTY_SEAT_BODY(MountQueue);
    if (!save_mount_ || !rested_(to.acts))
        return std::nullopt;
    const proto::SlotIndex slot = save_mount_->ask.index.block_slot();

    const Known known = on_known_(to, slot);
    if (known == Known::Finished)
        return std::nullopt;
    SaveMount& m = *save_mount_;

    if (known == Known::LoadDue)
        return LoadDue{.load = *m.then_load, .save = SaveRef{.path = m.ask.path, .bytes = m.bytes}};
    if (m.step == SaveMount::Step::Mirror && !m.fill) {
        if (!begin_mirror_(to.core, m))
            return on_timeout_(to, slot);
        if (m.fill)
            return std::nullopt;
    }

    const bool bounded = m.step != SaveMount::Step::Mirror && m.step != SaveMount::Step::SaveStates;
    if (bounded && m.due.expired(clock_))
        return on_timeout_(to, slot);
    switch (m.step) {
        case SaveMount::Step::Unmount:
            advance_unmount_(to.acts, slot);
            return std::nullopt;
        case SaveMount::Step::Act:
            if (m.gen)
                return std::nullopt;
            if (m.ask.path.view().empty()) {
                advance_detach_(to.acts, slot);
            } else {
                advance_attach_(to.acts, slot);
            }
            return std::nullopt;
        case SaveMount::Step::Mirror:
            advance_mirror_();
            return std::nullopt;
        case SaveMount::Step::SaveStates:
            return std::nullopt;
        case SaveMount::Step::Announce:
        case SaveMount::Step::ClassHalf:
            return std::nullopt;
    }
    return std::nullopt;
}

bool MountQueue::rested_(cores::ILadderHost& acts) {
    if (!save_mount_)
        return false;
    SaveMount& m = *save_mount_;
    const bool saves_rest = m.quiet != std::chrono::milliseconds::zero();
    if (!saves_rest && !m.drive_rests)
        return true;
    const bool saves_home = !saves_rest
        || (m.quiet_from.expired(clock_) && acts.saves_quiet(m.quiet));
    const bool drive_home = !m.drive_rests
        || (m.drive_from.expired(clock_) && acts.images_quiet(kDriveRest));
    if (!(saves_home && drive_home) && !m.due.expired(clock_))
        return false;
    if (!drive_home)
        tally_.changes_over_writes.add();
    m.quiet = {};
    m.drive_rests = false;
    m.due = os::Deadline::in(clock_, kSaveMountBound);
    return true;
}

MountQueue::Known MountQueue::on_known_(const Lends& to, proto::SlotIndex slot) {
    if (!save_mount_)
        return Known::Waits;
    SaveMount& m = *save_mount_;
    if (m.step == SaveMount::Step::Act) {
        if (!m.gen)
            return Known::Waits;
        const cores::SaveExtent e = to.acts.save_extent();
        if (e.act != m.gen)
            return Known::Waits;
        if (e.answer == cores::SaveVerdict::Declined)
            m.gen = {};
        if (e.answer != cores::SaveVerdict::Known)
            return Known::Waits;
        m.bytes = e.size_bytes;

        if (m.ask.path.view().empty()) {
            m.step = SaveMount::Step::ClassHalf;
        } else {
            m.caps_word = caps_word_(to.core, m);
            if (!order_savestates_(to, m))
                m.step = SaveMount::Step::Announce;
        }
    }
    if (m.step == SaveMount::Step::SaveStates) {
        if (!savestates_home_(to, m))
            return Known::Waits;
        m.due = os::Deadline::in(clock_, kSaveMountBound);
        m.step = SaveMount::Step::Announce;
    }
    if (m.step == SaveMount::Step::Announce) {
        if (m.fill) {

            if (!m.bytes.empty())
                m.fill->seal();
            m.fill.reset();
        }
        if (m.then_load)
            return Known::LoadDue;
        if (!announce_(to.acts, slot))
            return Known::Waits;
        m.step = SaveMount::Step::ClassHalf;
    }
    if (m.step != SaveMount::Step::ClassHalf)
        return Known::Waits;
    if (m.class_follows) {

        const bool ordered = m.ask.path.view().empty()
            ? order_class_eject_(to.acts, m.ask.index)
            : order_class_mount_(to.acts, m.ask, m.bytes);
        if (!ordered)
            return Known::Waits;
    }
    finish_save_mount_(to, true);
    return Known::Finished;
}

bool MountQueue::announce_(cores::ILadderHost& acts, proto::SlotIndex slot) {
    if (!save_mount_)
        return false;
    const SaveMount& m = *save_mount_;

    if (m.ask.servant == MountAsk::Servant::Control)
        return acts.order(
            proto::LinkOp::BindSlot{.slot = slot, .bind = proto::LinkOp::SlotBind::Announce}
        );
    const auto id = acts.intern_path(m.ask.path.view(), m.bytes);
    if (!id)
        return false;
    const std::optional<proto::WideIoIndex> word = m.index_word();
    return acts.order(
        proto::LinkOp::BindSlot{
            .slot = slot,
            .bind = proto::LinkOp::SlotBind::Mount,
            .bracketed = m.bracketed,
            .sends_index = word.has_value(),
            .path = *id,
            .index_word = word.value_or(proto::WideIoIndex{})
        }
    );
}

bool MountQueue::order_class_mount_(
    cores::ILadderHost& acts,
    const MountAsk& ask,
    proto::FileSize bytes
) {
    const auto id = acts.intern_path(ask.path.view(), bytes);
    if (!id)
        return false;
    return acts.order(proto::LinkOp::BindMount{.index = ask.index, .perform = true, .image = *id});
}

bool MountQueue::order_class_eject_(cores::ILadderHost& acts, proto::IoIndex index) {
    return acts.order(proto::LinkOp::BindMount{.index = index, .perform = true});
}

std::optional<MountQueue::LoadDue> MountQueue::on_timeout_(const Lends& to, proto::SlotIndex slot) {
    if (!save_mount_)
        return std::nullopt;
    SaveMount& m = *save_mount_;
    const bool mount = !m.ask.path.view().empty();
    if (mount && m.old_gone) {

        if (m.ask.servant != MountAsk::Servant::Control)
            (void)order_unmount_(to.acts, m, slot);
        (void)to.acts.order(proto::LinkOp::DetachSave{.slot = slot, .act = to.acts.next_act()});
    }
    if (m.then_load) {

        to.acts.io().tally.open_saves_skipped.add();
        return LoadDue{.load = *m.then_load};
    }

    if (m.class_follows)
        (void)order_class_eject_(to.acts, m.ask.index);
    finish_save_mount_(to, false);
    return std::nullopt;
}

void MountQueue::advance_unmount_(cores::ILadderHost& acts, proto::SlotIndex slot) {
    if (!save_mount_)
        return;
    SaveMount& m = *save_mount_;
    if (!order_unmount_(acts, m, slot))
        return;
    m.step = SaveMount::Step::Act;
    advance_detach_(acts, slot);
}

bool MountQueue::order_unmount_(
    cores::ILadderHost& acts,
    const SaveMount& m,
    proto::SlotIndex slot
) {
    const std::optional<proto::WideIoIndex> word = m.index_word();
    return acts.order(
        proto::LinkOp::BindSlot{
            .slot = slot,
            .bind = proto::LinkOp::SlotBind::Unmount,
            .bracketed = m.bracketed,
            .sends_index = word.has_value(),
            .index_word = word.value_or(proto::WideIoIndex{})
        }
    );
}

void MountQueue::advance_detach_(cores::ILadderHost& acts, proto::SlotIndex slot) {
    if (!save_mount_)
        return;
    const proto::ActKey g = acts.next_act();
    if (!acts.order(proto::LinkOp::DetachSave{.slot = slot, .act = g}))
        return;
    save_mount_->gen = g;
}

void MountQueue::advance_attach_(cores::ILadderHost& acts, proto::SlotIndex slot) {
    if (!save_mount_)
        return;
    SaveMount& m = *save_mount_;
    const std::string_view path = m.ask.path.view();
    const auto id = acts.intern_path(path, proto::FileSize{});
    if (!id)
        return;
    const proto::ActKey g = acts.next_act();

    (void)refusal_reader_.take_if_changed(refusals_);

    const bool creates = m.bracketed || m.then_load || m.ask.servant == MountAsk::Servant::Save;
    if (!acts.order(
            proto::LinkOp::AttachSave{.slot = slot, .manual = !creates, .path = *id, .act = g}
        ))
        return;
    m.gen = g;
    m.old_gone = true;
}

std::optional<proto::WideIoIndex> MountQueue::caps_word_(
    const NegotiatedCore& core,
    const SaveMount& m
) {
    const cores::CoreProfile& named = core.named_profile();
    const proto::IoIndex index = m.ask.index;
    if (m.bytes.empty()
        || cores::mount_index_form_of(named.slots, index) != cores::MountIndexForm::ImageCaps)
        return std::nullopt;
    const Ex<svc::GcrCaps> caps = svc::mounted_caps(
        vfs_,
        m.ask.path.view(),
        cores::disk_formats_of(named, index)
    );
    if (!caps) {
        tally_.caps_unread.add();
        return std::nullopt;
    }
    return caps->mount_word(index);
}

bool MountQueue::order_savestates_(const Lends& to, SaveMount& m) {
    const std::span<const proto::IoIndex> media = to.core.loaded_profile().savestate_media;
    if (m.bytes.empty() || m.then_load || !std::ranges::contains(media, m.ask.index))
        return false;
    const proto::ActKey gen = to.acts.next_act();
    if (!to.acts.order_savestates(savestate_name_(to.core, m), gen))
        return false;
    m.savestate_gen = gen;
    m.due = os::Deadline::in(clock_, cores::kSaveStateHoldBound);
    m.step = SaveMount::Step::SaveStates;
    return true;
}

std::string_view MountQueue::savestate_name_(const NegotiatedCore& core, const SaveMount& m) const {
    for (const proto::IoIndex index : core.loaded_profile().savestate_media) {
        std::string_view path;
        if (index == m.ask.index) {
            path = m.ask.path.view();
        } else if (const auto held = mounted_.find(index.block_slot()); held && held->opened) {
            path = held->path.view();
        }
        if (!infra::extension(path).empty())
            return path;
    }
    return core.core_name().view();
}

bool MountQueue::savestates_home_(const Lends& to, const SaveMount& m) {
    if (to.acts.savestates_answered().at_or_past(m.savestate_gen))
        return true;
    if (!m.due.expired(clock_))
        return false;
    to.acts.io().tally.savestate_hold_expiries.add();
    return true;
}

bool MountQueue::begin_mirror_(const NegotiatedCore& core, SaveMount& m) {
    m.step = SaveMount::Step::Act;
    const cores::CoreProfile& p = core.loaded_profile();
    const std::optional<cores::DiskMirror> mirror = cores::mirror_of(p.slots, m.ask.index);
    if (!mirror)
        return true;
    m.old_gone = true;
    auto source = svc::open_mirror_source(
        vfs_,
        m.ask.path.view(),
        cores::disk_formats_of(p, m.ask.index),
        mirror->room
    );
    const bool imaged = source && *source != nullptr;
    if (!source)
        tally_.mirror_fills_refused.add();
    if (source && !imaged)
        tally_.mirror_fills_skipped.add();
    auto fill = MirrorFill::open(
        imaged ? std::move(*source) : std::unique_ptr<svc::IMirrorSource>{},
        *mirror,
        p.windows,
        aperture_,
        window_map_
    );
    if (!fill) {
        tally_.mirrors_lost.add();
        return false;
    }
    if (imaged)
        tally_.mirror_fills.add();
    m.fill.emplace(std::move(*fill));
    m.step = SaveMount::Step::Mirror;
    return true;
}

void MountQueue::advance_mirror_() {
    if (!save_mount_ || !save_mount_->fill)
        return;
    SaveMount& m = *save_mount_;
    auto done = m.fill->step();
    if (!done || *done) {
        if (!done)
            tally_.mirror_fills_refused.add();
        m.step = SaveMount::Step::Act;
        m.due = os::Deadline::in(clock_, kSaveMountBound);
    }
}

void MountQueue::finish_save_mount_(const Lends& to, bool ok, bool quiet) {
    if (!save_mount_)
        return;
    const proto::IoIndex index = save_mount_->ask.index;
    const CorrelationTag tag = save_mount_->ask.tag;
    const UiRequest::Kind which = save_mount_->ask.which;
    quiet = quiet || save_mount_->start;
    const bool servant = save_mount_->ask.servant != MountAsk::Servant::None;
    quiet = quiet || servant;
    const proto::SlotIndex slot = index.block_slot();
    const bool mounting = ok && !save_mount_->ask.path.view().empty();
    const std::optional<svc::MountRefusal> refused = mounting ? refusal_at_(slot)
                                                              : std::optional<svc::MountRefusal>{};
    if (save_mount_->ask.servant == MountAsk::Servant::Control) {
        if (ok)
            announced_ = announced_.with(slot);
    } else if (const auto held = mounted_.find(slot)) {
        *held = ok && !refused
            ? SlotImage{.path = save_mount_->ask.path, .opened = !save_mount_->bytes.empty()}
            : SlotImage{};
    }

    const std::optional<MountAsk> settled = servant || save_mount_->then_load
        ? std::nullopt
        : std::optional<MountAsk>{save_mount_->ask};
    save_mount_.reset();
    if (settled)
        to.slots.settle(*settled, mounting && !refused, to.core.remembered_stem());
    if (refused) {

        if (!servant) {
            to.acts.io().events.push(
                Event::MountRefused{.slot = slot, .reason = *refused},
                Event::Head{ERR_SITE(), {}, tag}
            );
        }
    } else if (ok && !quiet) {
        tally_.save_mounts_done.add();
        to.acts.io().events.push(
            Event::SdActivity{.index = proto::WideIoIndex::of(index).fio_byte()},
            Event::Head{ERR_SITE(), {}, kUncaused}
        );
        publish_done_(to.acts.io(), which, tag);
    } else if (!quiet) {
        to.acts.io().events.push(
            Event::InfoRequest{.id = InfoId::ImageMountFailed, .gen = to.core.conf_scope().gen},
            Event::Head{ERR_SITE(), {}, tag}
        );
    }
    arm_next_mount(to);
}

std::optional<svc::MountRefusal> MountQueue::refusal_at_(proto::SlotIndex slot) noexcept {
    const std::optional<svc::MountRefusalNote> note = refusal_reader_.take_if_changed(refusals_);
    if (!note || note->slot != slot || svc::is_save_row(note->reason))
        return std::nullopt;
    return note->reason;
}

void MountQueue::arm_next_mount(const Lends& to) {
    TASTY_SEAT_BODY(MountQueue);

    if (to.content_tx_live) {
        tx_deferred_ = tx_deferred_
            || held_mount_.has_value()
            || !start_mounts_.empty()
            || !boot_images_.empty();
        return;
    }
    while (!mount_busy_(to.ladder) && (!start_mounts_.empty() || !boot_images_.empty())) {
        if (!start_mounts_.empty()) {
            const MountAsk next = start_mounts_.front();
            start_mounts_.pop_front();
            arm_start_mount_(to, next);
            continue;
        }
        const MountAsk next = boot_images_.front();
        boot_images_.pop_front();
        arm_boot_image_(to.core, next);
    }
    if (mount_busy_(to.ladder) || !held_mount_.has_value())
        return;
    const MountAsk next = *held_mount_;
    held_mount_.reset();
    arm_mount(to, next);
}

void MountQueue::arm_start_mount_(const Lends& to, const MountAsk& ask) {
    const cores::CoreProfile& profile = to.core.loaded_profile();
    switch (cores::start_mount_of(profile, ask.index)) {
        case cores::StartMount::AsPick:
            tally_.remembered_mounts_armed.add();
            arm_mount(to, ask);
            start_pick_ladder_ = to.ladder.live();
            return;
        case cores::StartMount::Unmodelled:
            tally_.remembered_mounts_skipped.add();
            return;
        case cores::StartMount::Generic:
            break;
    }
    switch (cores::role_of(profile, ask.index)) {
        case cores::SlotRole::Disc:
            tally_.remembered_mounts_skipped.add();
            return;
        case cores::SlotRole::Servant:
            tally_.remembered_mounts_skipped.add();
            return;
        case cores::SlotRole::Save:
        case cores::SlotRole::Drive:

            tally_.remembered_mounts_armed.add();
            tally_.mounts_armed.add();
            save_mount_.emplace(
                SaveMount{
                    .ask = ask,
                    .due = os::Deadline::in(clock_, kSaveMountBound),
                    .bracketed = false,
                    .start = true
                }
            );
            return;
        case cores::SlotRole::Image:
        case cores::SlotRole::Ladder:
            break;
    }
    if (!vfs_.open(ask.path.view(), svc::OpenMode::Read)) {
        tally_.remembered_mounts_skipped.add();
        return;
    }
    tally_.remembered_mounts_armed.add();
    if (cores::role_of(profile, ask.index) == cores::SlotRole::Ladder) {
        arm_mount(to, ask);
        start_pick_ladder_ = to.ladder.live();
        return;
    }
    arm_plain_mount_(to, ask);
}

bool MountQueue::read_remembered_mounts(RememberedFiles files, const NegotiatedCore& core) {
    TASTY_SEAT_BODY(MountQueue);
    start_mounts_.clear();
    if (!core.conf_str() || files == RememberedFiles::Ignore)
        return false;
    bool slot0_held = false;
    const proto::ItemTable items = core.conf_str()->item_table();
    for (const proto::Item& it : items.items()) {
        if (it.kind != proto::ItemKind::MountSlot || !it.store_name || !it.digit)
            continue;
        const proto::FileSlotDigit digit = *it.digit;
        std::string path = read_remembered_path(
            vfs_,
            core.remembered_stem(),
            proto::FileRowId::mount(digit.io_index())
        );
        if (path.empty())
            path = default_image_(core, items.subfield(it, 1));
        if (path.empty())
            continue;

        slot0_held = slot0_held || digit == proto::FileSlotDigit::zero();
        const proto::IoIndex io = digit.io_index();
        MountAsk ask{
            .which = UiRequest::Kind::MountImage,
            .index = io,
            .tag = kUncaused,
            .source = SlotSource::Remembered
        };

        if (cores::mount_index_form_of(core.named_profile().slots, io)
            == cores::MountIndexForm::ExtOrdinal) {
            ask.index_word = proto::WideIoIndex::of(
                                 io,
                                 proto::ext_subindex(path, items.subfield(it, 1))
            )
                                 .fio_byte();
        }
        if (!ask.path.assign(path)) {
            tally_.remembered_mounts_skipped.add();
            continue;
        }
        start_mounts_.push_back(ask);
    }
    return slot0_held;
}

std::string MountQueue::default_image_(const NegotiatedCore& core, std::string_view exts) {
    const std::string_view ext = core.named_profile().default_image_ext;
    bool listed = false;
    for (std::size_t i = 0; !listed && !ext.empty() && i + kExtChars <= exts.size(); i += kExtChars)
        listed = infra::ieq(exts.substr(i, kExtChars), ext);
    const std::string_view name = core.remembered_stem().view();
    if (!listed || name.empty())
        return {};
    const std::string file = std::string(name).append(".").append(ext);
    const std::string dest = svc::card_rel({svc::kSavesDir, core.folders().save.view(), file});

    const Ex<svc::StorageProbe::Presence> there = vfs_.probe().presence(dest);
    if (!there) {
        std::fprintf(
            stderr,
            "mister: cannot look at %s; the slot starts with no image\n",
            dest.c_str()
        );
        return {};
    }
    if (*there == svc::StorageProbe::Presence::Present)
        return dest;

    const std::string home = svc::games_dir(core.folders().home.view(), vfs_);
    std::optional<std::string> ref = vfs_.find_in({.dir = home, .name = file});
    const std::string_view own = core.conf_str()->name();
    if (!ref && !infra::ieq(own, name)) {
        const std::string own_home = svc::games_dir(own, vfs_);
        const std::string own_file = std::string(own).append(".").append(ext);
        ref = vfs_.find_in({.dir = own_home, .name = own_file});
    }
    if (!ref)
        return {};
    const auto bytes = svc::read_bounded(vfs_, *ref, kDefaultImageMax.advance(proto::FileSize{1}));
    if (bytes
        && !proto::FileSize::of(std::span<const std::byte>(*bytes))
                .within(proto::FileSize{1}, kDefaultImageMax)) {
        std::fprintf(
            stderr,
            "mister: %s is empty or over 64 KiB; the slot starts with no image\n",
            ref->c_str()
        );
        return {};
    }

    if (!bytes || !card_.replace_file(dest, *bytes)) {
        std::fprintf(
            stderr,
            "mister: could not make %s from %s; the slot starts with no image\n",
            dest.c_str(),
            ref->c_str()
        );
        return {};
    }
    return dest;
}

void MountQueue::queue_boot_images(const StartChain& chain) {
    TASTY_SEAT_BODY(MountQueue);
    boot_images_.clear();
    for (const StartFile& f : chain.boot_images()) {
        MountAsk ask{
            .which = UiRequest::Kind::MountImage,
            .index = f.dest.sub().slot_index(),
            .path = f.path,
            .tag = kUncaused,
            .index_word = f.dest.fio_byte(),
            .source = SlotSource::Start
        };
        boot_images_.push_back(ask);
    }
}

void MountQueue::arm_boot_image_(const NegotiatedCore& core, const MountAsk& ask) {
    switch (cores::role_of(core.loaded_profile(), ask.index)) {
        case cores::SlotRole::Save:
        case cores::SlotRole::Drive:
            tally_.boot_images_armed.add();
            tally_.mounts_armed.add();
            save_mount_.emplace(
                SaveMount{
                    .ask = ask,
                    .due = os::Deadline::in(clock_, kSaveMountBound),
                    .bracketed = false,
                    .start = true
                }
            );
            return;
        case cores::SlotRole::Disc:
        case cores::SlotRole::Image:
        case cores::SlotRole::Ladder:
        case cores::SlotRole::Servant:
            tally_.boot_images_skipped.add();
            return;
    }
}

void MountQueue::after_content_tx(const Lends& to) {
    TASTY_SEAT_BODY(MountQueue);
    if (!tx_deferred_ || to.content_tx_live)
        return;
    tx_deferred_ = false;
    arm_next_mount(to);
}

void MountQueue::load_gone(const Lends& to, bool save_opened) {
    TASTY_SEAT_BODY(MountQueue);
    if (!save_holds_load())
        return;
    finish_save_mount_(to, save_opened, true);
}

void MountQueue::arm_load_save(const MountAsk& ask, const ContentRequest& load) {
    TASTY_SEAT_BODY(MountQueue);
    save_mount_.emplace(
        SaveMount{.ask = ask, .due = os::Deadline::in(clock_, kSaveMountBound), .then_load = load}
    );
}

void MountQueue::drop() noexcept {
    TASTY_SEAT_BODY(MountQueue);
    save_mount_.reset();
    held_mount_.reset();
    start_mounts_.clear();
    boot_images_.clear();
    start_pick_ladder_ = false;
    before_ladder_.reset();
    tx_deferred_ = false;
    mounted_ = {};
    announced_ = {};
}

std::optional<SlotHolding> MountQueue::ladder_ended() noexcept {
    TASTY_SEAT_BODY(MountQueue);
    start_pick_ladder_ = false;
    return std::exchange(before_ladder_, std::nullopt);
}

void MountQueue::publish_refusal_(
    OwnerIo& io,
    UiRequest::Kind which,
    Errc code,
    CorrelationTag tag
) noexcept {
    io.events.push(
        Event::RequestRefused{.which = which, .why = code},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

void MountQueue::publish_done_(OwnerIo& io, UiRequest::Kind which, CorrelationTag tag) noexcept {
    if (tag == kUncaused)
        return;
    io.events.push(Event::RequestDone{.which = which}, Event::Head{ERR_SITE(), {}, tag});
}

}
