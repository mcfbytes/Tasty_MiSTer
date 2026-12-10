// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/cec_state_machine.h"
#include "svc/video/adv7513_reg_map.h"

#include "hal/hdmi_int.h"
#include "hal/reg_field.h"
#include "infra/endian.h"
#include "os/clock.h"
#include "os/delay.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdio>

#include "infra/prelude.h"
#include "video_service_detail.h"

namespace mister::svc::video {

namespace {

using adv7513::RegWrite;

struct CecRxBuffer {
    os::I2cReg header;
    os::I2cReg length;
    hal::RegField<std::uint8_t> ready;
    hal::RegField<std::uint8_t> rank;
};

constexpr CecRxBuffer kRxRows[] = {
    {os::I2cReg{0x15}, os::I2cReg{0x25}, {.lsb = 0, .mask = 0x01}, {.lsb = 0, .mask = 0x03}},
    {os::I2cReg{0x27}, os::I2cReg{0x37}, {.lsb = 1, .mask = 0x01}, {.lsb = 2, .mask = 0x03}},
    {os::I2cReg{0x38}, os::I2cReg{0x48}, {.lsb = 2, .mask = 0x01}, {.lsb = 4, .mask = 0x03}},
};
static_assert(std::size(kRxRows) == CecStateMachine::kRxBuffers, "one row per ADV7513 RX buffer");

constexpr os::I2cReg kCecRegRxStatus{0x26};
constexpr os::I2cReg kCecRegRxReady{0x49};
constexpr os::I2cReg kCecRegRxBuffers{0x4A};
constexpr os::I2cReg kMainRegInt1Status{0x97};

constexpr hal::RegField<std::uint8_t> kRxReadyBits{.lsb = 0, .mask = 0x07};

constexpr hal::RegField<std::uint8_t> kRxReleaseBracket{.lsb = 3, .mask = 0x01};

constexpr os::I2cReg kMainRegCecI2cAddr{0xE1};
constexpr os::I2cReg kMainRegCecPower{0xE2};
constexpr os::I2cReg kMainRegInt1Enable{0x95};

constexpr os::I2cReg kCecRegTxHeader{0x00};
constexpr os::I2cReg kCecRegTxData0{0x01};
constexpr os::I2cReg kCecRegTxLength{0x10};
constexpr os::I2cReg kCecRegTxEnable{0x11};
constexpr os::I2cReg kCecRegTxRetry{0x12};
constexpr os::I2cReg kCecRegTxCounter{0x14};

constexpr os::I2cReg kCecRegLogAddrMask{0x4B};
constexpr os::I2cReg kCecRegLogAddr01{0x4C};
constexpr os::I2cReg kCecRegLogAddr2{0x4D};
constexpr os::I2cReg kCecRegClkDiv{0x4E};
constexpr os::I2cReg kCecRegClkCount{0x4F};
constexpr os::I2cReg kCecRegSoftReset{0x50};

constexpr hal::RegField<std::uint8_t> kClkDivider{.lsb = 2, .mask = 0x3F};
constexpr hal::RegField<std::uint8_t> kClkEnable{.lsb = 0, .mask = 0x01};

struct TxStatus {
    static constexpr hal::RegField<std::uint8_t> kRetryTimeout{.lsb = 3, .mask = 0x01};
    static constexpr hal::RegField<std::uint8_t> kArbitration{.lsb = 4, .mask = 0x01};
    static constexpr hal::RegField<std::uint8_t> kDone{.lsb = 5, .mask = 0x01};
    static constexpr hal::RegField<std::uint8_t> kAll{.lsb = 3, .mask = 0x07};
    std::uint8_t v = 0;

    [[nodiscard]] constexpr bool failed() const noexcept {
        return kRetryTimeout.test(v) || kArbitration.test(v);
    }

    [[nodiscard]] constexpr bool done() const noexcept { return kDone.test(v); }

    [[nodiscard]] constexpr bool any() const noexcept { return kAll.test(v); }

    [[nodiscard]] constexpr RegWrite ack() const noexcept {
        return RegWrite{kMainRegInt1Status, static_cast<std::uint8_t>(v & kAll.word_mask())};
    }
};

constexpr RegWrite kCecMapAt{kMainRegCecI2cAddr, 0x78};
constexpr RegWrite kCecPowerUp{kMainRegCecPower, 0x00};
constexpr RegWrite kInt1EnableCec{
    kMainRegInt1Enable,
    static_cast<std::uint8_t>(kRxReadyBits.word_mask() | TxStatus::kAll.word_mask())
};
constexpr RegWrite kInt1EnableNone{kMainRegInt1Enable, 0x00};
constexpr RegWrite kInt1AckAll{kMainRegInt1Status, 0xFF};
constexpr RegWrite kInt1AckRx{kMainRegInt1Status, kRxReadyBits.word_mask()};
constexpr RegWrite kInt1AckTx{kMainRegInt1Status, TxStatus::kAll.word_mask()};
constexpr RegWrite kInt1AckTxDone{kMainRegInt1Status, TxStatus::kDone.word_mask()};
constexpr RegWrite kTxStop{kCecRegTxEnable, 0x00};
constexpr RegWrite kTxStart{kCecRegTxEnable, 0x01};

constexpr RegWrite kTxRetryThree{kCecRegTxRetry, 0x20};
constexpr RegWrite kTxRetryNone{kCecRegTxRetry, 0x00};

constexpr RegWrite kLogAddrSlot0Only{kCecRegLogAddrMask, 0x10};
constexpr RegWrite kLogAddrNone{kCecRegLogAddrMask, 0x00};
constexpr RegWrite kSoftResetAssert{kCecRegSoftReset, 0x01};
constexpr RegWrite kSoftResetRelease{kCecRegSoftReset, 0x00};

constexpr RegWrite kRxReleaseAll{kCecRegRxBuffers, 0x0F};
constexpr RegWrite kRxBracketOnly{kCecRegRxBuffers, kRxReleaseBracket.word_mask()};

struct CecTimingRow {
    os::I2cReg reg;
    float period_ns;
};

constexpr CecTimingRow kTimingRows[] = {
    {os::I2cReg{0x51}, 4500.0f},
    {os::I2cReg{0x53}, 4200.0f},
    {os::I2cReg{0x55}, 4800.0f},
    {os::I2cReg{0x57}, 3700.0f},
    {os::I2cReg{0x59}, 3400.0f},
    {os::I2cReg{0x5B}, 4000.0f},
    {os::I2cReg{0x5D}, 2400.0f},
    {os::I2cReg{0x5F}, 1950.0f},
    {os::I2cReg{0x61}, 2850.0f},
    {os::I2cReg{0x63}, 600.0f},
    {os::I2cReg{0x65}, 1500.0f},
    {os::I2cReg{0x67}, 1800.0f},
    {os::I2cReg{0x69}, 1050.0f},
    {os::I2cReg{0x6B}, 3600.0f},
    {os::I2cReg{0x6E}, 250.0f},
    {os::I2cReg{0x71}, 300.0f},
    {os::I2cReg{0x73}, 900.0f},
    {os::I2cReg{0x75}, 1200.0f},
};
static_assert(CecClockKhz::mhz12().divider() == 15u, "12 MHz divides by 16");
static_assert(CecClockKhz::mhz50().divider() == 49u, "50 MHz divides by 50");

enum class ClkBlock : std::uint8_t { Held, Running };

[[nodiscard]] constexpr RegWrite clock_divider(CecClockKhz clock, ClkBlock block) noexcept {
    const RegWrite held{kCecRegClkDiv, kClkDivider.set(0, {clock.divider()})};
    if (block == ClkBlock::Held)
        return held;
    return RegWrite{kCecRegClkDiv, kClkEnable.set(held.val, {1})};
}

[[nodiscard]] std::array<RegWrite, 2> timing_writes(
    const CecTimingRow& row,
    CecClockKhz clock
) noexcept {
    std::array<std::uint8_t, sizeof(std::uint16_t)> ticks{};
    infra::store_be<std::uint16_t>(std::span{ticks}, clock.ticks_in(row.period_ns));
    return {RegWrite{row.reg, ticks.front()}, RegWrite{row.reg.plus(1), ticks.back()}};
}

[[nodiscard]] Ex<void> put(adv7513::IRegMap& map, RegWrite w) {
    if (auto r = map.write(w.reg, w.val); !r) {
        return err(r.error().code, ERR_SITE(), r.error().detail);
    }
    return {};
}

struct RxSlot {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr const CecRxBuffer& regs() const noexcept { return kRxRows[v]; }

    [[nodiscard]] constexpr std::uint8_t bit() const noexcept { return regs().ready.word_mask(); }

    [[nodiscard]] constexpr RegWrite release_open() const noexcept {
        return RegWrite{kCecRegRxBuffers, kRxReleaseBracket.set(bit(), {1})};
    }

    [[nodiscard]] constexpr RegWrite ack() const noexcept {
        return RegWrite{kMainRegInt1Status, bit()};
    }
};

struct RxReady {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr RxReady of(std::uint8_t reg) noexcept {
        return RxReady{kRxReadyBits.get(reg)};
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr bool holds(RxSlot slot) const noexcept { return (v & slot.bit()) != 0; }

    [[nodiscard]] constexpr std::uint32_t depth() const noexcept {
        return static_cast<std::uint32_t>(std::popcount(v));
    }
};

struct RxOrder {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr std::uint8_t rank_of(RxSlot slot) const noexcept {
        return slot.regs().rank.get(v);
    }

    [[nodiscard]] constexpr std::optional<RxSlot> oldest_ready(RxReady ready) const noexcept {
        std::optional<RxSlot> selected;
        std::uint8_t oldest = 0;
        for (std::uint8_t i = 0; i < CecStateMachine::kRxBuffers; ++i) {
            const RxSlot slot{i};
            if (!ready.holds(slot))
                continue;
            const std::uint8_t rank = rank_of(slot);
            if (rank == 0)
                continue;
            if (!selected || rank < oldest) {
                oldest = rank;
                selected = slot;
            }
        }
        if (selected)
            return selected;
        for (std::uint8_t i = 0; i < CecStateMachine::kRxBuffers; ++i) {
            if (ready.holds(RxSlot{i}))
                return RxSlot{i};
        }
        return std::nullopt;
    }
};

[[nodiscard]] Ex<void> release_rx(const adv7513::Io& io, RxSlot slot) {
    if (auto r = put(*io.cec, slot.release_open()); !r)
        return r;
    if (io.delay) {
        io.delay->sleep_for(CecStateMachine::kReleasePulse);
    }
    return put(*io.cec, kRxBracketOnly);
}

[[nodiscard]] Ex<void> set_clock(const adv7513::Io& io, CecClockKhz clock) {
    if (auto r = put(*io.cec, clock_divider(clock, ClkBlock::Held)); !r)
        return r;
    for (const CecTimingRow& row : kTimingRows) {
        for (const RegWrite& w : timing_writes(row, clock)) {
            if (auto r = put(*io.cec, w); !r)
                return r;
        }
    }
    if (auto r = put(*io.cec, RegWrite{kCecRegClkCount, clock.count_byte()}); !r)
        return r;
    return put(*io.cec, clock_divider(clock, ClkBlock::Running));
}

}

Ex<CecMessage> CecStateMachine::decode_rx(
    const adv7513::Io& io,
    os::I2cReg hdr_reg,
    CecLength length
) {
    CecMessage msg{};
    msg.length = length;
    auto h = io.cec->read(hdr_reg);
    if (!h)
        return err(h.error().code, ERR_SITE(), h.error().detail);
    msg.route = CecHeader{*h}.route();
    const os::I2cReg opcode_reg = hdr_reg.plus(1);
    if (length.has_opcode()) {
        auto op = io.cec->read(opcode_reg);
        if (!op)
            return err(op.error().code, ERR_SITE(), op.error().detail);
        msg.opcode = cec_opcode_of_byte(*op);
    }
    const std::span<std::uint8_t> payload = length.payload_of(msg.data);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        auto d = io.cec->read(opcode_reg.plus(i + 1));
        if (!d)
            return err(d.error().code, ERR_SITE(), d.error().detail);
        payload[i] = *d;
    }
    return msg;
}

Ex<void> CecStateMachine::poll_deadline(const adv7513::Io& io) {
    last_.reset();

    if (state_ == CecState::Disabled || state_ == CecState::AwaitingInit) {
        return {};
    }
    if (!io.cec || !io.main || !io.hdmi) {
        return err(Errc::negotiation, ERR_SITE());
    }

    if (state_ != CecState::Idle)
        return {};

    if (!io.hdmi->hdmi_int_asserted())
        return {};

    auto ready_reg = io.cec->read(kCecRegRxReady);
    if (!ready_reg)
        return err(ready_reg.error().code, ERR_SITE(), ready_reg.error().detail);
    const RxReady ready = RxReady::of(*ready_reg);
    if (ready.empty()) {

        return put(*io.main, kInt1AckRx);
    }

    max_rx_depth_ = std::max(max_rx_depth_, ready.depth());

    auto order = io.cec->read(kCecRegRxStatus);
    if (!order)
        return err(order.error().code, ERR_SITE(), order.error().detail);

    const std::optional<RxSlot> selected = RxOrder{*order}.oldest_ready(ready);
    if (!selected)
        return {};
    const RxSlot slot = *selected;

    auto len_raw = io.cec->read(slot.regs().length);
    if (!len_raw)
        return err(len_raw.error().code, ERR_SITE(), len_raw.error().detail);
    if (const auto length = CecLength::of(*len_raw)) {
        auto msg = decode_rx(io, slot.regs().header, *length);
        if (!msg)
            return std::unexpected(msg.error());
        last_ = *msg;
    } else {
        rx_rejected_.add();
    }

    if (auto r = release_rx(io, slot); !r)
        return r;
    rx_released_.add();

    return put(*io.main, slot.ack());
}

Ex<void> CecStateMachine::bring_up(
    const adv7513::Io& io,
    std::optional<CecClockKhz> clock,
    CecLogicalAddress la
) {
    if (!io.cec || !io.main || !io.delay || !io.clock)
        return err(Errc::negotiation, ERR_SITE());
    state_ = CecState::Disabled;
    if (auto r = put(*io.main, kCecMapAt); !r)
        return r;
    if (auto r = put(*io.main, kCecPowerUp); !r)
        return r;
    if (auto r = put(*io.main, kInt1EnableCec); !r)
        return r;
    if (auto r = put(*io.main, kInt1AckAll); !r)
        return r;

    if (auto r = put(*io.cec, kSoftResetAssert); !r)
        return r;
    io.delay->sleep_for(kSoftResetHold);
    if (auto r = put(*io.cec, kSoftResetRelease); !r)
        return r;

    auto use = resolve_clock(io, clock);
    if (!use)
        return std::unexpected(use.error());
    if (!*use)
        return {};
    if (auto r = set_clock(io, **use); !r)
        return r;

    if (auto r = put(*io.cec, kTxStop); !r)
        return r;
    if (auto r = put(*io.cec, kRxReleaseAll); !r)
        return r;
    if (auto r = put(*io.cec, kRxBracketOnly); !r)
        return r;
    if (auto r = put(*io.main, kInt1AckAll); !r)
        return r;
    tx_fail_streak_ = infra::Tally{};
    state_ = CecState::Idle;
    return answer_as_(io, la);
}

Ex<void> CecStateMachine::answer_as_(const adv7513::Io& io, CecLogicalAddress la) {
    if (!io.cec)
        return err(Errc::negotiation, ERR_SITE());

    const CecRoute slots01{CecLogicalAddress::broadcast(), la};
    if (auto r = put(*io.cec, kLogAddrSlot0Only); !r)
        return r;
    if (auto r = put(*io.cec, slots01.header().written_to(kCecRegLogAddr01)); !r)
        return r;
    if (auto r = put(*io.cec, CecLogicalAddress::broadcast().written_to(kCecRegLogAddr2)); !r) {
        return r;
    }
    logical_ = la;
    return {};
}

Ex<bool> CecStateMachine::transmit(
    const adv7513::Io& io,
    const CecMessage& m,
    CecRetry retry,
    os::RawMonotonicClock::time_point now
) {
    if (state_ != CecState::Idle)
        return false;
    if (!io.cec || !io.main)
        return err(Errc::negotiation, ERR_SITE());
    if (auto r = put(*io.cec, kTxStop); !r)
        return std::unexpected(r.error());
    if (auto r = put(*io.main, kInt1AckTx); !r)
        return std::unexpected(r.error());
    if (auto r = put(*io.cec, m.route.header().written_to(kCecRegTxHeader)); !r) {
        return std::unexpected(r.error());
    }
    if (m.length.has_opcode()) {
        if (auto r = put(*io.cec, RegWrite{kCecRegTxData0, wire_of(m.opcode)}); !r) {
            return std::unexpected(r.error());
        }
        const std::span<const std::uint8_t> payload = m.length.payload_of(m.data);
        for (std::size_t i = 0; i < payload.size(); ++i) {
            if (auto r = put(*io.cec, RegWrite{kCecRegTxData0.plus(i + 1), payload[i]}); !r) {
                return std::unexpected(r.error());
            }
        }
    }
    if (auto r = put(*io.cec, m.length.written_to(kCecRegTxLength)); !r) {
        return std::unexpected(r.error());
    }
    const bool retries = retry == CecRetry::Retry;
    if (auto r = put(*io.cec, retries ? kTxRetryThree : kTxRetryNone); !r) {
        return std::unexpected(r.error());
    }
    auto counter = io.cec->read(kCecRegTxCounter);
    if (!counter)
        return err(counter.error().code, ERR_SITE(), counter.error().detail);
    tx_counter_start_ = *counter;
    tx_deadline_ = now + (retries ? kTxTimeoutRetry : kTxTimeout);
    state_ = CecState::WaitingTx;
    if (auto r = put(*io.cec, kTxStart); !r) {
        finish_tx(CecTxResult::Nack);
        return std::unexpected(r.error());
    }
    return true;
}

Ex<std::optional<CecTxResult>> CecStateMachine::poll_tx(
    const adv7513::Io& io,
    os::RawMonotonicClock::time_point now
) {
    if (state_ != CecState::WaitingTx)
        return std::optional<CecTxResult>{};
    if (!io.cec || !io.main)
        return err(Errc::negotiation, ERR_SITE());
    auto raw = io.main->read(kMainRegInt1Status);
    if (!raw)
        return err(raw.error().code, ERR_SITE(), raw.error().detail);
    const TxStatus status{*raw};
    if (status.failed() || status.done()) {
        const CecTxResult r = status.failed() ? CecTxResult::Nack : CecTxResult::Ok;
        const RegWrite ack = status.failed() ? status.ack() : kInt1AckTxDone;
        finish_tx(r);
        if (auto w = put(*io.cec, kTxStop); !w)
            return std::unexpected(w.error());
        if (auto w = put(*io.main, ack); !w)
            return std::unexpected(w.error());
        return std::optional<CecTxResult>{r};
    }
    auto tx_en = io.cec->read(kCecRegTxEnable);
    if (!tx_en)
        return err(tx_en.error().code, ERR_SITE(), tx_en.error().detail);
    auto counter = io.cec->read(kCecRegTxCounter);
    if (!counter)
        return err(counter.error().code, ERR_SITE(), counter.error().detail);

    if (*counter != tx_counter_start_ && *tx_en == kTxStop.val) {
        finish_tx(CecTxResult::Ok);
        return std::optional<CecTxResult>{CecTxResult::Ok};
    }
    if (now < tx_deadline_)
        return std::optional<CecTxResult>{};
    if (*counter != tx_counter_start_) {
        finish_tx(CecTxResult::Ok);
        return std::optional<CecTxResult>{CecTxResult::Ok};
    }
    finish_tx(CecTxResult::Timeout);
    if (auto w = put(*io.cec, kTxStop); !w)
        return std::unexpected(w.error());
    if (auto w = put(*io.main, kInt1AckTx); !w)
        return std::unexpected(w.error());
    return std::optional<CecTxResult>{CecTxResult::Timeout};
}

Ex<void> CecStateMachine::shut_down(const adv7513::Io& io) {
    state_ = CecState::Disabled;
    if (!io.cec || !io.main)
        return err(Errc::negotiation, ERR_SITE());
    if (auto r = put(*io.cec, kTxStop); !r)
        return r;
    if (auto r = put(*io.cec, kLogAddrNone); !r)
        return r;
    if (auto r = put(*io.main, kInt1EnableNone); !r)
        return r;
    return put(*io.main, kInt1AckAll);
}

void CecStateMachine::finish_tx(CecTxResult r) noexcept {
    if (r == CecTxResult::Ok) {
        tx_fail_streak_ = infra::Tally{};
    } else {
        tx_failures_.add();
        tx_fail_streak_.add();
    }
    state_ = CecState::Idle;
}

Ex<std::optional<CecClockKhz>> CecStateMachine::resolve_clock(
    const adv7513::Io& io,
    std::optional<CecClockKhz> asked
) {
    if (!probed_) {
        if (auto r = set_clock(io, CecClockKhz::mhz12()); !r)
            return std::unexpected(r.error());
        if (auto r = answer_as_(io, CecLogicalAddress::free_use()); !r) {
            return std::unexpected(r.error());
        }
        const CecRoute self{logical_, logical_};
        if (auto r = put(*io.main, kInt1AckTx); !r)
            return std::unexpected(r.error());
        if (auto r = put(*io.cec, self.header().written_to(kCecRegTxHeader)); !r) {
            return std::unexpected(r.error());
        }
        if (auto r = put(*io.cec, CecLength::header_only().written_to(kCecRegTxLength)); !r) {
            return std::unexpected(r.error());
        }
        if (auto r = put(*io.cec, kTxRetryNone); !r)
            return std::unexpected(r.error());

        auto first = probe_once(io);
        if (!first)
            return std::unexpected(first.error());
        std::optional<std::chrono::nanoseconds> fastest = *first;

        if (fastest && *fastest >= kProbeFastBelow) {
            auto second = probe_once(io);
            if (!second)
                return std::unexpected(second.error());
            fastest = *second ? std::optional{std::min(*fastest, **second)} : std::nullopt;
        }
        probed_ = true;
        if (fastest) {
            detected_ = *fastest < kProbeFastBelow ? CecClockKhz::mhz50() : CecClockKhz::mhz12();
        }
        std::fprintf(
            stderr,
            "mister: cec: clock probe: %s\n",
            !detected_                               ? "no clock, CEC stays off"
                : *detected_ == CecClockKhz::mhz50() ? "50 MHz"
                                                     : "12 MHz"
        );
    }
    if (!detected_)
        return std::optional<CecClockKhz>{};
    return std::optional<CecClockKhz>{asked.value_or(*detected_)};
}

Ex<std::optional<std::chrono::nanoseconds>> CecStateMachine::probe_once(const adv7513::Io& io) {
    const os::RawMonotonicClock::time_point t0 = io.clock->now();
    if (auto r = put(*io.cec, kTxStart); !r)
        return std::unexpected(r.error());
    std::optional<std::chrono::nanoseconds> finished{};
    for (;;) {
        const std::chrono::nanoseconds elapsed = io.clock->now() - t0;
        auto raw = io.main->read(kMainRegInt1Status);
        if (!raw)
            return err(raw.error().code, ERR_SITE(), raw.error().detail);
        if (TxStatus{*raw}.any()) {
            finished = elapsed;
            break;
        }
        if (elapsed >= kProbeLimit)
            break;
        io.delay->sleep_for(kProbeStep);
    }
    if (auto r = put(*io.cec, kTxStop); !r)
        return std::unexpected(r.error());
    if (auto r = put(*io.main, kInt1AckTx); !r)
        return std::unexpected(r.error());
    return finished;
}

}
