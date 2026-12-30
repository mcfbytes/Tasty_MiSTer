// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "app/recents/ui_write_marks.h"
#include "app/recents/verdict_sinks.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/tally.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/pool_slot.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/serial.h"
#include "infra/xthread/park_wake.h"
#include "svc/card_writer.h"
#include "svc/io_coworker.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app::recents {

struct WriteArmSeq {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::ThroughZero<std::uint32_t>;
    using serial_order = infra::serial::Order;

    [[nodiscard]] constexpr WriteArmSeq next() const noexcept { return infra::serial::next(*this); }

    [[nodiscard]] constexpr bool ahead_of(WriteArmSeq earlier) const noexcept {
        return infra::serial::ahead(*this, earlier.v);
    }

    friend constexpr bool operator==(WriteArmSeq, WriteArmSeq) = default;
};

class UiWriteLane final : public svc::IIoCoworker {
    TASTY_SEAT_MEDIATOR(Ui, Io);

public:
    static constexpr std::size_t kRelCap = 256;

    static constexpr std::size_t kBytes = 72u * 1024u;

    static constexpr std::size_t kShadowBytes = 24u * 1024u;
    static constexpr std::size_t kDepth = 4;

    struct Target {
        std::string_view rel;
        std::string_view retire{};
    };

    struct Slot {
        TASTY_SEAT_MEDIATOR(Any, Any);
        FixedStr<kRelCap, StrFit::Reject> rel{};
        FixedStr<kRelCap, StrFit::Reject> retire{};
        bool remove = false;
        std::uint32_t len = 0;

        std::optional<Error> fault{};
        std::byte data[kBytes]{};
    };

    using Chan = xthread::LoanChannel<Slot, kDepth, SeatTag::Ui, SeatTag::Io>;

    explicit UiWriteLane(const svc::Vfs& vfs) noexcept
        : vfs_(vfs),
          card_(vfs),
          chan_(xthread::Polled{}, xthread::Polled{}) {}

    UiWriteLane(const svc::Vfs& vfs, xthread::WakeRef<SeatTag::Io> io_wake) noexcept
        : vfs_(vfs),
          card_(vfs),
          chan_(io_wake, xthread::Polled{}) {}

    UiWriteLane(const UiWriteLane&) = delete;
    UiWriteLane& operator=(const UiWriteLane&) = delete;
    UiWriteLane(UiWriteLane&&) = delete;
    UiWriteLane& operator=(UiWriteLane&&) = delete;
    ~UiWriteLane() override = default;

    [[nodiscard]] Ex<void> arm(
        std::string_view rel,
        std::span<const std::byte> bytes,
        VerdictSink sink = VerdictSink::None
    ) noexcept;

    [[nodiscard]] Ex<void> arm(
        Target target,
        std::span<const std::byte> bytes,
        VerdictSink sink = VerdictSink::None
    ) noexcept;

    [[nodiscard]] Ex<void> arm_remove(Target target, VerdictSink sink = VerdictSink::None) noexcept;

    void tick(VerdictSinks sinks) noexcept;

    [[nodiscard]] Ex<std::span<const std::byte>> peek(std::string_view rel) const noexcept;

    [[nodiscard]] bool pending(std::string_view rel) const noexcept;

    [[nodiscard]] bool holds(std::string_view rel) const noexcept;

    [[nodiscard]] infra::Tally refusals() const noexcept { return ui_.refusals; }

    [[nodiscard]] infra::Tally failures() const noexcept { return ui_.failures; }

    [[nodiscard]] infra::Tally writes() const noexcept { return ui_.writes; }

    [[nodiscard]] std::optional<Error> last_fault() const noexcept { return ui_.last_fault_; }

    [[nodiscard]] std::size_t in_flight() const noexcept;

    void serve() noexcept override;
    [[nodiscard]] bool idle() const noexcept override;

    void drain_on_caller() noexcept;

    [[nodiscard]] const UiWriteMarks& marks() const noexcept { return marks_; }

    [[nodiscard]] Chan& channel_for_test() noexcept { return chan_; }

private:
    struct Shadow {
        FixedStr<kRelCap, StrFit::Reject> rel{};
        std::uint32_t len = 0;
        WriteArmSeq seq{};
        bool live = false;
        bool held = false;
        VerdictSink sink = VerdictSink::None;
        std::byte data[kShadowBytes]{};
    };

    struct Ui {
        WriteArmSeq seq{};
        infra::IndexedArray<Shadow, kDepth, xthread::PoolSlot> shadow{};
        infra::Tally refusals{};
        infra::Tally failures{};
        infra::Tally writes{};
        std::optional<Error> last_fault_{};
    };

    [[nodiscard]] std::optional<Error> perform_(const Slot& job) noexcept;

    const svc::Vfs& vfs_;
    svc::CardWriter card_;
    Ui ui_{};
    UiWriteMarks marks_{};
    Chan chan_;
};

}
