// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/atari8/cart_write_back.h"

#include <algorithm>
#include <array>
#include <utility>

#include "cores/atari8/atari8_wire.h"
#include "cores/atari8/cart_form.h"
#include "cores/atari8/cart_kib.h"
#include "cores/atari8/cart_layout.h"
#include "cores/atari8/cart_match.h"
#include "cores/atari8/sio_dma.h"
#include "infra/message_sum.h"
#include "infra/span_cut.h"

namespace mister::cores::atari8 {

namespace {

constexpr Atari8Address kCartMemory{0x0280'0000};
constexpr proto::FileSize kSecondCart = kStackableFirstCart;
constexpr proto::FileSize kCorinaEeprom{0x10'0000};

constexpr proto::FileSize kCorinaFrom{0x8'0000};
constexpr proto::FileSize kCorinaEepromBytes{0x2000};
constexpr proto::FileSize kCorinaClearBytes{0x8'0000};

constexpr proto::FileSize kActBytes{proto::kMailboxActBytes};

constexpr proto::FileSize kCorina512Image{0x8'2000};
constexpr proto::FileSize kCorina1024Image{0x10'2000};

constexpr proto::FileOffset kCarChecksum{8};

[[nodiscard]] Atari8Address cart_base(CartSlot slot) noexcept {
    switch (slot) {
        case CartSlot::First:
            break;
        case CartSlot::Second:
            return kCartMemory.advanced(kSecondCart);
    }
    return kCartMemory;
}

[[nodiscard]] proto::MailboxAct download(Atari8Address at) noexcept {
    return infra::make<proto::MailboxAct>(proto::MailboxAct::AddressedDownload{
        .address = at.aux(),
        .index = wire::kDmaIndex,
        .len = proto::MailboxActLen::whole()
    });
}

}

CartWriteBack::Stretch CartWriteBack::Stretch::of(Atari8Address from, proto::FileSize want) {
    Stretch s{.from = from, .want = want};
    want.reserve_in(s.bytes);
    return s;
}

proto::FileSize CartWriteBack::Stretch::home() const noexcept {
    return proto::FileSize::of(std::span(bytes));
}

infra::Percent CartWriteBack::Stretch::share_home() const noexcept {
    return infra::Percent::share(
        home().file_word<std::uint64_t>(),
        infra::Percent::Whole{want.file_word<std::uint64_t>()}
    );
}

infra::ByteCount CartWriteBack::Stretch::next_length() const noexcept {
    return infra::ByteCount::of(
        (want - home()).min(proto::FileSize::of(kMostUpload)).file_word<std::uint64_t>()
    );
}

proto::MailboxAct CartWriteBack::Stretch::next_read() const noexcept {
    return dma_read(from.advanced(home()), next_length());
}

void CartWriteBack::Stretch::take(std::span<const std::byte> act_bytes) {
    const std::span<const std::byte> piece = next_length().first_in(act_bytes);
    bytes.insert(bytes.end(), piece.begin(), piece.end());
}

void CartWriteBack::begin_core() noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    save_.reset();
    owed_ = ServantNotice::None;
    reset();
}

void CartWriteBack::reset() noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    first_ = {};
    second_ = {};
    phase_ = save_ ? Phase::Save : Phase::Idle;
    next_poll_ = {};
    boot_asked_.reset();
    boot_owed_ = false;
    landing_.reset();
    save_asked_ = false;
    eeprom_ = {};
}

void CartWriteBack::landing(CartSlot slot) noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    drop(slot);
    landing_ = slot;
}

void CartWriteBack::landing_refused(CartSlot slot) noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    if (landing_ == slot)
        landing_.reset();
}

void CartWriteBack::hold(CartSlot slot, Held held) noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    const bool corina = held.match.layout == CartLayout::Corina;
    const proto::FileSize reach = held.reach;
    landing_refused(slot);
    drop(slot);
    bay_(slot) = Bay{.held = std::move(held), .selected = true};
    overlay_(slot, reach);
    if (!corina)
        return;
    moving_ = slot;
    eeprom_ = Stretch::of(cart_base(slot).advanced(kCorinaFrom), kCorinaEepromBytes);
    if (save_)
        end_save_();
    phase_ = Phase::MoveRead;
}

void CartWriteBack::drop(CartSlot slot) noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    bay_(slot) = {};
    if (landing_ == slot) {
        landing_.reset();
        overlay_(slot, std::nullopt);
    }
    if (save_ && save_->slot == slot) {
        save_.reset();
        phase_ = Phase::Idle;
    }
    if (moving_ == slot && moving_now_()) {
        eeprom_ = {};
        phase_ = Phase::Idle;
    }
}

void CartWriteBack::deselect() noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    first_.selected = false;
    second_.selected = false;
}

CartSelects CartWriteBack::selects() const noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    const auto mode = [](const Bay& bay) {
        return bay.held && bay.selected ? bay.held->match.mode : CartMode::kOff;
    };
    return CartSelects{.first = mode(first_), .second = mode(second_)};
}

void CartWriteBack::ask_boot(CartSlot slot) noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    boot_asked_ = slot;
}

bool CartWriteBack::take_boot() noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    return std::exchange(boot_owed_, false);
}

ServantNotice CartWriteBack::take_notice() noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    return std::exchange(owed_, ServantNotice::None);
}

infra::Tally CartWriteBack::saves_failed() const noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    return failed_;
}

bool CartWriteBack::busy() const noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    return boot_asked_.has_value() || boot_owed_ || moving_now_();
}

bool CartWriteBack::saving() const noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    return phase_ == Phase::Save;
}

std::optional<infra::Percent> CartWriteBack::save_in_hand() const noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    if (!save_)
        return std::nullopt;
    return save_->image.share_home();
}

proto::MailboxAct CartWriteBack::next(ActBytes bytes, NotBefore) noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    if (phase_ == Phase::Idle || phase_ == Phase::Poll)
        phase_ = polls_() ? Phase::Poll : Phase::Idle;
    switch (phase_) {
        case Phase::Idle:
            return {};
        case Phase::Poll: {
            proto::MailboxRun run{bytes};
            (void)run.add(wire::get(wire::ReadRegister::Flash));
            return infra::make<proto::MailboxAct>(proto::MailboxAct::CommandRun{
                .not_before = boot_asked_ ? NotBefore{} : next_poll_,
                .commands = run.commands()
            });
        }
        case Phase::MoveRead:
        case Phase::MoveWrite:
        case Phase::MoveClear:
            return move_act_(bytes);
        case Phase::Save:
            return save_ ? save_->image.next_read() : proto::MailboxAct{};
    }
    return {};
}

void CartWriteBack::settled(
    const proto::MailboxResult& result,
    ActBytes bytes,
    NotBefore now
) noexcept {
    TASTY_SEAT_BODY(CartWriteBack);
    if (result.end != proto::MailboxResult::End::Done) {
        if (result.end == proto::MailboxResult::End::Refused)
            refused_();
        return;
    }
    switch (phase_) {
        case Phase::Idle:
            return;
        case Phase::Poll:
            phase_ = Phase::Idle;
            next_poll_ = now + kPollPeriod;
            if (result.replies.kept != proto::ReplyCount{})
                polled_(CartFlash{result.replies.replies[proto::ReplyIndex{}]}, now);
            return;
        case Phase::MoveRead:
            eeprom_.take(bytes);
            if (!eeprom_.whole())
                return;
            moved_ = {};
            phase_ = Phase::MoveWrite;
            return;
        case Phase::MoveWrite:
            moved_ += kActBytes;
            if (moved_ < kCorinaEepromBytes)
                return;
            eeprom_ = {};
            moved_ = {};
            phase_ = Phase::MoveClear;
            return;
        case Phase::MoveClear:
            moved_ += kActBytes;
            if (moved_ == kCorinaClearBytes)
                phase_ = Phase::Idle;
            return;
        case Phase::Save:
            if (!save_) {
                phase_ = Phase::Idle;
                return;
            }
            save_->image.take(bytes);
            if (!save_->image.whole())
                return;
            if (!write_save_()) {
                if (Bay& bay = bay_(save_->slot); bay.held)
                    bay.retry = true;
                fail_save_();
            } else if (owed_ == ServantNotice::None) {
                owed_ = save_->asked ? ServantNotice::CartSaveAnswered : ServantNotice::CartSaved;
            }
            end_save_();
            return;
    }
}

CartWriteBack::Bay& CartWriteBack::bay_(CartSlot slot) noexcept {
    switch (slot) {
        case CartSlot::First:
            break;
        case CartSlot::Second:
            return second_;
    }
    return first_;
}

bool CartWriteBack::moving_now_() const noexcept {
    return phase_ == Phase::MoveRead || phase_ == Phase::MoveWrite || phase_ == Phase::MoveClear;
}

bool CartWriteBack::polls_() const noexcept {
    return first_.held.has_value() || second_.held.has_value() || boot_asked_.has_value();
}

void CartWriteBack::polled_(CartFlash flash, NotBefore now) noexcept {
    if (boot_asked_) {
        boot_owed_ = flash.boots_on_mount();
        flash = flash.without_write_of(*boot_asked_);
        boot_asked_.reset();
    }
    read_flash_(flash, now);
}

void CartWriteBack::read_flash_(CartFlash flash, NotBefore now) noexcept {
    if (flash.written()) {
        quiet_at_ = now + kAutosaveQuiet;
        Bay& bay = bay_(flash.wrote());
        bay.written = bay.held.has_value();
    }
    save_asked_ = save_asked_ || flash.save_now();
    if (landing_)
        return;
    const bool asked = std::exchange(save_asked_, false);
    if (asked || (flash.autosave() && quiet_at_ <= now))
        start_save_(asked);
}

std::optional<CartSlot> CartWriteBack::due_(bool asked) const noexcept {
    if (second_.written)
        return CartSlot::Second;
    if (first_.written)
        return CartSlot::First;
    if (asked && second_.retry)
        return CartSlot::Second;
    if (asked && first_.retry)
        return CartSlot::First;
    return std::nullopt;
}

void CartWriteBack::start_save_(bool asked) noexcept {
    while (const std::optional<CartSlot> slot = due_(asked)) {
        Bay& bay = bay_(*slot);
        const bool wanted = bay.held && bay.held->writable;
        bay.retry = false;
        if (bay.overlaid) {
            bay.written = false;
            if (wanted)
                fail_save_();
            continue;
        }
        first_.written = false;
        second_.written = false;
        save_ = save_of_(*slot);
        if (save_) {
            save_->asked = asked;
            phase_ = Phase::Save;
        } else if (wanted) {
            fail_save_();
        }
        return;
    }
}

void CartWriteBack::fail_save_() noexcept {
    owed_ = ServantNotice::WriteError;
    failed_.add();
}

void CartWriteBack::overlay_(CartSlot landed, std::optional<proto::FileSize> reach) noexcept {
    const auto over = [](Bay& bay) {
        if (!bay.held)
            return;
        bay.overlaid = true;
        bay.held->file.reset();
    };
    switch (landed) {
        case CartSlot::First:
            if (!reach || *reach > kStackableFirstCart)
                over(second_);
            return;
        case CartSlot::Second:
            if (first_.held && first_.held->reach > kStackableFirstCart)
                over(first_);
            return;
    }
}

std::optional<CartWriteBack::Save> CartWriteBack::save_of_(CartSlot slot) noexcept {
    std::optional<Held>& held = bay_(slot).held;
    if (!held || !held->writable || held->file == nullptr)
        return std::nullopt;
    const auto size = held->file->size();
    if (!size || size->empty())
        return std::nullopt;
    const bool car = size->bytes_past_whole(CartKib::kKib) == kCarHeaderBytes;
    const proto::FileOffset end = proto::kFileStart + *size;
    proto::FileOffset at = car ? proto::kFileStart + kCarHeaderBytes : proto::kFileStart;
    Atari8Address memory = cart_base(slot);
    const proto::FileSize body = end - at;
    if (body == kCorina512Image || body == kCorina1024Image) {
        memory = memory.advanced(kCorinaEeprom);
        at = end - kCorinaEepromBytes;
    }
    return Save{
        .slot = slot,
        .file = std::move(held->file),
        .at = at,
        .car = car,
        .image = Stretch::of(memory, end - at)
    };
}

bool CartWriteBack::write_save_() noexcept {
    svc::IFile& file = *save_->file;
    if (!file.write_all_at(save_->at, save_->image.bytes))
        return false;
    bool whole = true;
    if (save_->car) {
        CarChecksum checksum{};
        checksum.add(save_->image.bytes);
        std::array<std::byte, 4> sum{};
        checksum.store_be(sum);
        whole = file.write_all_at(kCarChecksum, sum).has_value();
    }
    return file.flush().has_value() && whole;
}

void CartWriteBack::end_save_() noexcept {
    if (std::optional<Held>& held = bay_(save_->slot).held)
        held->file = std::move(save_->file);
    save_.reset();
    phase_ = Phase::Idle;
}

void CartWriteBack::refused_() noexcept {
    if (save_) {
        fail_save_();
        end_save_();
    }
    if (phase_ == Phase::MoveRead) {

        if (std::optional<Held>& held = bay_(moving_).held)
            held->writable = false;
        eeprom_ = {};
        phase_ = Phase::Idle;
    }
}

proto::MailboxAct CartWriteBack::move_act_(ActBytes bytes) const noexcept {
    switch (phase_) {
        case Phase::MoveRead:
            return eeprom_.next_read();
        case Phase::MoveWrite:
            std::ranges::copy(
                infra::affine::first(
                    infra::affine::from(std::span<const std::byte>(eeprom_.bytes), moved_),
                    kActBytes
                ),
                bytes.begin()
            );
            return download(cart_base(moving_).advanced(kCorinaEeprom).advanced(moved_));
        case Phase::MoveClear:
            std::ranges::fill(bytes, std::byte{0});
            return download(cart_base(moving_).advanced(kCorinaFrom).advanced(moved_));
        case Phase::Idle:
        case Phase::Poll:
        case Phase::Save:
            break;
    }
    return {};
}

static_assert(
    kCorinaEepromBytes / kActBytes * kActBytes == kCorinaEepromBytes
        && kCorinaClearBytes / kActBytes * kActBytes == kCorinaClearBytes,
    "atari800.cpp:701-707: 8 KiB moved, 512 KiB cleared, in whole act buffers"
);

}
