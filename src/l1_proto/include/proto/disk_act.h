// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>

#include "hal/types.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "proto/capture_tag.h"
#include "proto/disk_address.h"
#include "proto/disk_status_tag.h"
#include "proto/types.h"

namespace mister::proto {

inline constexpr std::size_t kDiskActBytes = 512;

inline constexpr std::size_t kDiskFrameBytes = 2352;

inline constexpr std::size_t kDiskSlotBytes = 16384;

inline constexpr infra::ByteCount kDiskCaptureBytes{4 * kDiskActBytes};

struct DiskAct {

    enum class Kind : std::uint8_t { None, Out, In, Signal, Hold };

    enum class Carriage : std::uint8_t { Any, LinkOnly, Captured, Held, Following };

    using NotBefore = os::RawMonotonicClock::time_point;

    static constexpr std::uint32_t kWordBytes = hal::word_bytes(hal::Width::Word);

    [[nodiscard]] static constexpr DiskAct none() noexcept { return DiskAct{}; }

    [[nodiscard]] static constexpr DiskAct out(hal::LinkWord opcode, std::uint16_t len) noexcept {
        DiskAct act;
        act.kind_ = Kind::Out;
        act.last_ = false;
        act.opcode_ = opcode;
        act.len_ = len;
        return act;
    }

    [[nodiscard]] static constexpr DiskAct in(hal::LinkWord opcode, std::uint16_t len) noexcept {
        DiskAct act;
        act.kind_ = Kind::In;
        act.last_ = false;
        act.opcode_ = opcode;
        act.len_ = len;
        return act;
    }

    [[nodiscard]] static constexpr DiskAct out(
        hal::LinkWord opcode,
        infra::ByteCount len
    ) noexcept {
        return out(opcode, wire_len_(len));
    }

    [[nodiscard]] static constexpr DiskAct in(hal::LinkWord opcode, infra::ByteCount len) noexcept {
        return in(opcode, wire_len_(len));
    }

    [[nodiscard]] static constexpr DiskAct signal(
        hal::LinkWord opcode,
        bool last,
        std::optional<hal::LinkWord> word
    ) noexcept {
        DiskAct act;
        act.kind_ = Kind::Signal;
        act.last_ = last;
        act.opcode_ = opcode;
        if (word) {
            act.has_word_ = true;
            act.word_ = *word;
        }
        return act;
    }

    [[nodiscard]] static constexpr DiskAct hold(NotBefore at) noexcept {
        DiskAct act;
        act.kind_ = Kind::Hold;
        act.last_ = false;
        act.not_before_ = at;
        return act;
    }

    [[nodiscard]] constexpr Kind kind() const noexcept { return kind_; }

    [[nodiscard]] constexpr bool last() const noexcept { return last_; }

    [[nodiscard]] constexpr hal::LinkWord opcode() const noexcept { return opcode_; }

    [[nodiscard]] constexpr std::uint16_t len() const noexcept { return len_; }

    [[nodiscard]] constexpr FioWordCount words() const noexcept {
        return FioWordCount{1u}
        + FioWordCount::whole_in(infra::ByteCount{len_}, framing_)
            + FioWordCount{has_word_ ? 1u : 0u}
        + (addressed_ ? DiskAddress::kWords : FioWordCount{});
    }

    [[nodiscard]] static constexpr FioWordCount max_words() noexcept {
        return FioWordCount{1u + kDiskActBytes / kWordBytes} + DiskAddress::kWords;
    }

    [[nodiscard]] static constexpr FioWordCount max_wide_words() noexcept {
        return FioWordCount{1u + kDiskFrameBytes / kWordBytes} + DiskAddress::kWords;
    }

    [[nodiscard]] constexpr FioWordCount data_words() const noexcept {
        return FioWordCount::whole_in(infra::ByteCount{len_}, framing_);
    }

    [[nodiscard]] constexpr bool write_only(ReplyCount status_reads) const noexcept {
        const bool as_its_row = carriage_ == Carriage::Any || follows();
        return kind_ == Kind::Out
            && len_ != 0
            && !tagged_
            && as_its_row
            && status_reads == ReplyCount{};
    }

    [[nodiscard]] constexpr bool packed_block_out() const noexcept {
        return kind_ == Kind::Out
            && len_ != 0
            && len_ <= kDiskActBytes
            && framing_ == hal::Width::Word;
    }

    [[nodiscard]] static constexpr FioWordCount max_capture_words() noexcept {
        return FioWordCount{1u}
        + FioWordCount::whole_in(kDiskCaptureBytes, hal::Width::Word)
            + DiskAddress::kWords;
    }

    [[nodiscard]] static constexpr FioWordCount max_signal_words() noexcept {
        return FioWordCount{1u + 1u};
    }

    [[nodiscard]] constexpr std::optional<DiskAddress> address() const noexcept {
        if (!addressed_)
            return std::nullopt;
        return address_;
    }

    [[nodiscard]] constexpr DiskAct at(DiskAddress address) const noexcept {
        if (kind_ == Kind::None) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::at: no act to address");
        }
        DiskAct act = *this;
        act.addressed_ = true;
        act.address_ = address;
        return act;
    }

    [[nodiscard]] constexpr DiskAct tagged(DiskStatusTag tag) const noexcept {
        if (kind_ != Kind::Out && kind_ != Kind::In) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::tagged: not a block act");
        }
        DiskAct act = *this;
        act.tagged_ = true;
        act.tag_ = tag;
        return act;
    }

    [[nodiscard]] constexpr DiskAct widened() const noexcept {
        if (kind_ != Kind::Out && kind_ != Kind::In) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::widened: not a block act");
        }
        DiskAct act = *this;
        act.framing_ = hal::Width::Byte;
        return act;
    }

    [[nodiscard]] constexpr DiskAct confirming() const noexcept {
        if (kind_ != Kind::Out) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::confirming: not a block out");
        }
        DiskAct act = *this;
        act.confirms_ = true;
        return act;
    }

    [[nodiscard]] constexpr bool confirms() const noexcept { return confirms_; }

    [[nodiscard]] constexpr DiskAct captured(CaptureTag tag) const noexcept {
        if (kind_ != Kind::In || !addressed_ || tagged_) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::captured: not an addressed In");
        }
        DiskAct act = *this;
        act.carriage_ = Carriage::Captured;
        act.capture_ = tag;
        act.confirms_ = true;
        return act;
    }

    [[nodiscard]] constexpr std::optional<CaptureTag> capture() const noexcept {
        if (carriage_ != Carriage::Captured)
            return std::nullopt;
        return capture_;
    }

    [[nodiscard]] constexpr DiskAct over_link() const noexcept {
        if (kind_ != Kind::Out) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::over_link: not a block out");
        }
        DiskAct act = *this;
        act.carriage_ = Carriage::LinkOnly;
        return act;
    }

    [[nodiscard]] constexpr DiskAct following() const noexcept {
        if (kind_ != Kind::Out || tagged_ || carriage_ != Carriage::Any) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::following: not a plain out");
        }
        DiskAct act = *this;
        act.carriage_ = Carriage::Following;
        return act;
    }

    [[nodiscard]] constexpr bool follows() const noexcept {
        return carriage_ == Carriage::Following;
    }

    [[nodiscard]] constexpr DiskAct held() const noexcept {
        const bool block = kind_ == Kind::Out || kind_ == Kind::In;
        if (!block || !addressed_ || tagged_ || carriage_ != Carriage::Any) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::held: not an addressed block");
        }
        DiskAct act = *this;
        act.carriage_ = Carriage::Held;
        return act;
    }

    [[nodiscard]] constexpr bool is_held() const noexcept { return carriage_ == Carriage::Held; }

    [[nodiscard]] constexpr Carriage carriage() const noexcept { return carriage_; }

    [[nodiscard]] constexpr DiskAct ending() const noexcept {
        if (kind_ != Kind::Out) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::ending: not a block out");
        }
        DiskAct act = *this;
        act.last_ = true;
        return act;
    }

    [[nodiscard]] constexpr hal::Width framing() const noexcept { return framing_; }

    [[nodiscard]] constexpr DiskAct after(NotBefore at) const noexcept {
        if (kind_ == Kind::None || kind_ == Kind::Hold) {
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "DiskAct::after: no act to delay");
        }
        DiskAct act = *this;
        act.not_before_ = at;
        return act;
    }

    [[nodiscard]] constexpr NotBefore not_before() const noexcept { return not_before_; }

    [[nodiscard]] constexpr std::optional<DiskStatusTag> tag() const noexcept {
        if (!tagged_)
            return std::nullopt;
        return tag_;
    }

    [[nodiscard]] constexpr std::optional<hal::LinkWord> word() const noexcept {
        if (!has_word_)
            return std::nullopt;
        return word_;
    }

    [[nodiscard]] constexpr std::optional<DiskUnit> unit() const noexcept {
        if (unit_ == kNoUnit_)
            return std::nullopt;
        return unit_;
    }

    [[nodiscard]] constexpr DiskAct with_unit(DiskUnit unit) const noexcept {
        if (unit == kNoUnit_) {
            fatal(unit.refusal(Errc::slot_range, ERR_SITE()), "DiskAct::with_unit: not a unit");
        }
        DiskAct act = *this;
        act.unit_ = unit;
        return act;
    }

private:
    static_assert(
        kDiskSlotBytes <= std::numeric_limits<std::uint16_t>::max(),
        "an act's length field carries one slot"
    );

    [[nodiscard]] static constexpr std::uint16_t wire_len_(infra::ByteCount len) noexcept {
        return static_cast<std::uint16_t>(len.size());
    }

    static constexpr DiskUnit kNoUnit_{0xFF};

    Kind kind_ = Kind::None;
    bool last_ = true;
    bool has_word_ = false;
    bool addressed_ = false;
    DiskUnit unit_ = kNoUnit_;
    bool tagged_ = false;
    hal::LinkWord opcode_{};
    std::uint16_t len_ = 0;
    hal::LinkWord word_{};
    DiskAddress address_{};
    DiskStatusTag tag_{};
    hal::Width framing_ = hal::Width::Word;
    bool confirms_ = false;
    Carriage carriage_ = Carriage::Any;
    CaptureTag capture_{};
    NotBefore not_before_{};
};

static_assert(std::is_trivially_copyable_v<DiskAct>);
static_assert(
    sizeof(DiskAct) == 32u,
    "the loan slot's payload: twenty bytes of framing, address and status tag, the "
    "payload framing, the confirmation, the carriage and its tag, and the instant"
);
static_assert(DiskAct::max_words() == FioWordCount{259});
static_assert(DiskAct::max_wide_words() == FioWordCount{1179});
static_assert(DiskAct::max_capture_words() == FioWordCount{1027});
static_assert(
    DiskAct::max_capture_words() <= DiskAct::max_wide_words(),
    "a lane that stages the widest act stages the longest capture"
);
static_assert(
    DiskAct::in(hal::LinkWord{1}, 512).at(DiskAddress{2}).captured(CaptureTag{3}).confirms()
);
static_assert(DiskAct::in(hal::LinkWord{1}, infra::ByteCount{kDiskSlotBytes})
                  .widened()
                  .at(DiskAddress{2})
                  .held()
                  .is_held());
static_assert(DiskAct::out(hal::LinkWord{1}, 512).words() == FioWordCount{257});
static_assert(DiskAct::out(hal::LinkWord{1}, 1176).widened().words() == FioWordCount{1177});
static_assert(
    DiskAct::out(hal::LinkWord{1}, 96).widened().ending().last()
    && !DiskAct::out(hal::LinkWord{1}, 96).confirming().last()
);

}
