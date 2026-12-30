// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/atari8/atari8_servant.h"

#include <memory>
#include <utility>

#include "cores/atari8/atari8_decl.h"
#include "cores/atari8/cart_form.h"
#include "cores/atari8/cart_match.h"
#include "cores/atari8/cart_matches.h"
#include "cores/atari8/cart_mode.h"
#include "cores/atari8/cart_rows.h"
#include "cores/atari8/reboot_phase.h"
#include "cores/atari8/sio_slot.h"
#include "cores/atari8/sio_types.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/card_writer.h"
#include "svc/file.h"
#include "svc/vfs.h"

namespace mister::cores::atari8 {

Atari8Servant::Atari8Servant(const Wiring& w) noexcept
    : machine_(w.machine),
      vfs_(w.vfs),
      clock_(w.clock),
      sequencer_(w.machine) {
    switch (w.machine) {
        case Atari8Machine::Computer:
            disks_.emplace(Atari8Disks::Wiring{.vfs = w.vfs, .clock = w.clock});
            return;
        case Atari8Machine::Console:
            return;
    }
}

proto::MailboxAct Atari8Servant::serve(
    proto::MailboxSelectIndex select,
    const proto::user_io::PollFrame& frame,
    ActBytes bytes,
    BulkBytes
) noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    if (frame.kept != proto::ReplyCount{}) {
        if (select == kStatusSelect) {
            status_ = Atari8Status{frame.replies[kStatusReply]};
            sequencer_.on_status(status_);
        } else if (select == kRxSelect && disks_) {
            disks_->on_rx(SioRxStatus{frame.replies[kRxStatusReply]});
        }
    }
    if (in_flight_)
        return {};
    return compose_(bytes);
}

proto::MailboxAct Atari8Servant::settle(
    const proto::MailboxResult& result,
    ActBytes bytes,
    BulkBytes
) noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    const std::optional<Part> part = in_flight_;
    in_flight_.reset();
    const proto::MailboxAct::NotBefore now = clock_.now();
    if (part) {
        switch (*part) {
            case Part::Sequencer:
                sequencer_.settled(result);
                break;
            case Part::Disks:
                if (disks_ && disks_->settled(result, bytes, status_))
                    sequencer_.release_hold();
                break;
            case Part::Carts:
                carts_.settled(result, bytes, now);
                break;
            case Part::Tape:
                tape_.settled(result, bytes, now);
                break;
        }
    }
    return compose_(bytes);
}

void Atari8Servant::begin_core() noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    in_flight_.reset();
    notes_.clear();
    carts_turn_ = false;
    sequencer_.begin_core();
    if (disks_)
        disks_->begin_core();
    carts_.begin_core();
    tape_.begin_core();
    status_ = {};
}

void Atari8Servant::rebind(std::string_view stem, bool present) noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    (void)stem;
    (void)present;
    in_flight_.reset();
    notes_.clear();
    carts_.reset();
    tape_.unmount();
    sequencer_.order_reset();
    if (disks_)
        disks_->reset();
}

void Atari8Servant::release() noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    in_flight_.reset();
    notes_.clear();
    if (disks_)
        disks_->begin_core();
    carts_.begin_core();
    tape_.begin_core();
}

void Atari8Servant::opening(proto::WideIoIndex index) {
    TASTY_SEAT_BODY(Atari8Servant);
    notes_.push_back(Note{.kind = Note::Kind::Opening, .index = index});
}

void Atari8Servant::withdrawn(proto::WideIoIndex index) {
    TASTY_SEAT_BODY(Atari8Servant);
    const auto waiting = std::erase_if(notes_, [index](const Note& note) {
        return note.kind == Note::Kind::Opening && note.index == index;
    });
    if (waiting != 0)
        return;
    if (const auto cart = cart_slot_of(machine_, index.io()))
        carts_.landing_refused(*cart);
    unloaded(index);
}

void Atari8Servant::loaded(proto::WideIoIndex index, LoadChoice choice, std::string_view path) {
    TASTY_SEAT_BODY(Atari8Servant);
    notes_.push_back(
        Note{
            .kind = Note::Kind::Loaded,
            .index = index,
            .choice = choice,
            .path = std::string{path}
        }
    );
}

void Atari8Servant::unloaded(proto::WideIoIndex index) {
    TASTY_SEAT_BODY(Atari8Servant);
    notes_.push_back(Note{.kind = Note::Kind::Unloaded, .index = index});
}

void Atari8Servant::mounted(proto::IoIndex index, std::string_view path) {
    TASTY_SEAT_BODY(Atari8Servant);
    notes_.push_back(
        Note{
            .kind = Note::Kind::Mounted,
            .index = proto::WideIoIndex::of(index),
            .path = std::string{path}
        }
    );
}

bool Atari8Servant::settled_down() const noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    return notes_.empty() && at_rest_() && !carts_.saving();
}

std::optional<infra::Percent> Atari8Servant::save_in_hand() const noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    return carts_.save_in_hand();
}

ServantNotice Atari8Servant::take_notice() noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    return carts_.take_notice();
}

infra::Tally Atari8Servant::saves_failed() const noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    return carts_.saves_failed();
}

std::optional<TapeProgress> Atari8Servant::tape_progress() const noexcept {
    TASTY_SEAT_BODY(Atari8Servant);
    const auto at = tape_.position();
    if (!at)
        return std::nullopt;
    return TapeProgress{.name = tape_name_, .at = at->at, .size = at->size};
}

bool Atari8Servant::at_rest_() const noexcept {
    return sequencer_.phase() == RebootPhase::Rest
        && !carts_.busy()
        && !tape_.busy()
        && !(disks_ && disks_->booting());
}

bool Atari8Servant::may_carry_out_(const Note& note) const noexcept {
    if (!at_rest_())
        return false;
    const bool of_a_cart = note.kind != Note::Kind::Mounted
        && cart_slot_of(machine_, note.index.io()).has_value();
    return !of_a_cart || !carts_.saving();
}

void Atari8Servant::take_up_notes_() {
    while (!notes_.empty() && may_carry_out_(notes_.front())) {
        carry_out_(notes_.front());
        notes_.pop_front();
    }
}

void Atari8Servant::carry_out_(const Note& note) {
    const std::optional<CartSlot> cart = cart_slot_of(machine_, note.index.io());
    switch (note.kind) {
        case Note::Kind::Opening:
            if (cart)
                cart_opening_(*cart);
            return;
        case Note::Kind::Loaded:
            if (cart) {
                cart_loaded_(*cart, note);
            } else if (machine_ == Atari8Machine::Computer && status_.boots_on(note.index.io())) {
                sequencer_.order_cold_boot(false);
            }
            return;
        case Note::Kind::Unloaded:
            if (cart)
                cart_unloaded_(*cart);
            return;
        case Note::Kind::Mounted:
            image_mounted_(note);
            return;
    }
}

void Atari8Servant::cart_opening_(CartSlot slot) noexcept {
    switch (machine_) {
        case Atari8Machine::Computer:
            carts_.landing(slot);
            return;
        case Atari8Machine::Console:
            sequencer_.order_select(CartMode::kOff, Atari8Sequencer::AfterSelect::Rest);
            return;
    }
}

void Atari8Servant::cart_loaded_(CartSlot slot, const Note& note) {
    std::optional<CartWriteBack::Held> held = held_of_(note);
    switch (machine_) {
        case Atari8Machine::Computer:
            if (held) {
                carts_.hold(slot, std::move(*held));
            } else {
                carts_.drop(slot);
            }
            carts_.ask_boot(slot);
            return;
        case Atari8Machine::Console:
            sequencer_.order_select(
                held ? held->match.mode : CartMode::kOff,
                Atari8Sequencer::AfterSelect::ColdBoot
            );
            return;
    }
}

void Atari8Servant::cart_unloaded_(CartSlot slot) noexcept {
    switch (machine_) {
        case Atari8Machine::Computer:
            carts_.drop(slot);
            carts_.ask_boot(slot);
            return;
        case Atari8Machine::Console:
            sequencer_.order_select(CartMode::kOff, Atari8Sequencer::AfterSelect::ColdBoot);
            return;
    }
}

void Atari8Servant::image_mounted_(const Note& note) {
    if (!disks_)
        return;
    const proto::IoIndex row = note.index.io();
    if (const std::optional<SioSlot> slot = sio_slot_of(row)) {
        if (!disks_->mount(*slot, note.path, status_))
            return;
        deselect_carts_();
        if (*slot == SioSlot::BootD1)
            tape_.unmount();
        return;
    }
    if (row != kTapeSlot && row != kBootTapeSlot)
        return;
    std::unique_ptr<svc::IFile> tape;
    if (!note.path.empty()) {
        if (auto file = vfs_.open(note.path, svc::OpenMode::Read))
            tape = std::move(*file);
    }
    (void)tape_name_.assign(infra::basename(note.path));
    tape_.mount(std::move(tape), row == kBootTapeSlot);
}

std::optional<CartWriteBack::Held> Atari8Servant::held_of_(const Note& note) const {
    CartWriteBack::Held held{};
    if (machine_ == Atari8Machine::Computer
        && !status_.drives_read_only()
        && !vfs_.probe().write_protected(note.path)) {
        if (auto file = svc::CardWriter{vfs_}.open(note.path, svc::OpenMode::ReadWrite)) {
            held.file = std::move(*file);
            held.writable = true;
        }
    }
    if (held.file == nullptr) {
        auto file = vfs_.open(note.path, svc::OpenMode::Read);
        if (!file)
            return std::nullopt;
        held.file = std::move(*file);
    }
    const auto size = held.file->size();
    if (!size)
        return std::nullopt;
    const Ex<CartMatches>
        matches = match_file(*held.file, *size, cart_table(machine_), cart_form_of(note.index));
    if (!matches)
        return std::nullopt;
    const Ex<CartMatch> match = matches->pick(note.choice);
    if (!match)
        return std::nullopt;
    held.match = *match;
    held.reach = image_bytes(*match, cart_form_of(note.index), *size);
    return held;
}

void Atari8Servant::deselect_carts_() noexcept {
    carts_.deselect();
    sequencer_.on_carts(carts_.selects());
}

namespace {

[[nodiscard]] proto::MailboxAct::NotBefore due_at(const proto::MailboxAct& act) noexcept {
    if (const auto r = infra::as<proto::MailboxAct::CommandRun>(act))
        return r->not_before;
    if (const auto d = infra::as<proto::MailboxAct::AddressedDownload>(act))
        return d->not_before;
    if (const auto u = infra::as<proto::MailboxAct::AddressedUpload>(act))
        return u->not_before;
    return {};
}

[[nodiscard]] bool live(const proto::MailboxAct& act) noexcept {
    return infra::kind_of(act) != proto::MailboxAct::Kind::None;
}

}

proto::MailboxAct Atari8Servant::sent_(Part part, const proto::MailboxAct& act) noexcept {
    if (live(act))
        in_flight_ = part;
    return act;
}

proto::MailboxAct Atari8Servant::compose_(ActBytes bytes) noexcept {
    const proto::MailboxAct::NotBefore now = clock_.now();
    if (sequencer_.take_warm_boot() && disks_)
        disks_->warm_booted();
    take_up_notes_();
    sequencer_.on_carts(carts_.selects());
    const proto::MailboxAct reset = sent_(Part::Sequencer, sequencer_.next(bytes));
    if (in_flight_)
        return reset;
    if (!disks_)
        return carts_or_tape_(bytes, now);
    if (const std::optional<Atari8Disks::ColdBoot> boot = disks_->take_cold_boot()) {
        sequencer_.order_cold_boot(*boot == Atari8Disks::ColdBoot::Held);
        return sent_(Part::Sequencer, sequencer_.next(bytes));
    }
    const bool tape_boots = tape_.take_boot();
    if (tape_boots)
        deselect_carts_();
    if (tape_boots || carts_.take_boot()) {
        sequencer_.order_cold_boot(false);
        return sent_(Part::Sequencer, sequencer_.next(bytes));
    }
    if (carts_turn_) {
        const proto::MailboxAct other = carts_or_tape_(bytes, now);
        if (in_flight_ && due_at(other) <= now) {
            carts_turn_ = false;
            return other;
        }
        in_flight_.reset();
    }
    const proto::MailboxAct disk = sent_(Part::Disks, disks_->next(bytes, status_));
    if (in_flight_) {
        carts_turn_ = true;
        return disk;
    }
    return carts_or_tape_(bytes, now);
}

proto::MailboxAct Atari8Servant::carts_or_tape_(
    ActBytes bytes,
    proto::MailboxAct::NotBefore now
) noexcept {
    if (carts_.saving()) {

        const proto::MailboxAct tape = tape_.next(bytes, now);
        if (live(tape) && due_at(tape) <= now)
            return sent_(Part::Tape, tape);
    }
    const proto::MailboxAct carts = carts_.next(bytes, now);
    if (live(carts) && due_at(carts) <= now)
        return sent_(Part::Carts, carts);
    const proto::MailboxAct tape = tape_.next(bytes, now);
    if (live(tape) && (!live(carts) || due_at(tape) < due_at(carts)))
        return sent_(Part::Tape, tape);
    return live(carts) ? sent_(Part::Carts, carts_.next(bytes, now)) : carts;
}

}
