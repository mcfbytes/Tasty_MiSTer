// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/serial.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/wake_flag.h"
#include "proto/types.h"
#include "svc/io_coworker.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class DocReadLane final : public svc::IIoCoworker {
    TASTY_SEAT_MEDIATOR(Ui, Io);

public:
    static constexpr std::size_t kRelCap = 256;

    static constexpr std::size_t kPageBytes = 16u * 1024u;
    static constexpr std::size_t kDepth = 2;

    struct Ticket {
        std::uint32_t v = 0;
        using serial_rule = infra::serial::SkipZero<std::uint32_t>;

        [[nodiscard]] constexpr bool issued() const noexcept { return v != 0; }

        [[nodiscard]] constexpr Ticket next() const noexcept { return infra::serial::next(*this); }

        friend constexpr bool operator==(Ticket, Ticket) = default;
    };

    struct Answer {
        proto::FileOffset from{};
        proto::FileSize length{};
        bool ends = false;
        std::optional<Error> fault{};
    };

    struct Slot {
        TASTY_SEAT_MEDIATOR(Any, Any);
        FixedStr<kRelCap, StrFit::Reject> rel{};
        proto::FileOffset from{};
        Ticket ticket{};
        proto::FileSize length{};
        bool ends = false;
        std::optional<Error> fault{};
        std::byte data[kPageBytes]{};
    };

    using Chan = xthread::LoanChannel<Slot, kDepth, SeatTag::Ui, SeatTag::Io>;

    explicit DocReadLane(const svc::Vfs& vfs) noexcept;

    DocReadLane(const svc::Vfs& vfs, xthread::WakeFlag& io_wake) noexcept;
    DocReadLane(const DocReadLane&) = delete;
    DocReadLane& operator=(const DocReadLane&) = delete;
    DocReadLane(DocReadLane&&) = delete;
    DocReadLane& operator=(DocReadLane&&) = delete;
    ~DocReadLane() override = default;

    [[nodiscard]] Ex<Ticket> ask(std::string_view rel, proto::FileOffset from) noexcept;

    [[nodiscard]] std::optional<Answer> take(Ticket ticket, std::span<std::byte> into) noexcept;

    void forget(Ticket ticket) noexcept;

    [[nodiscard]] infra::Tally refusals() const noexcept { return ui_.refusals; }

    static constexpr svc::LaneClass kLaneClass = svc::LaneClass::Bulk;

    void serve() noexcept override;
    [[nodiscard]] bool idle() const noexcept override;

    [[nodiscard]] Chan& channel_for_test() noexcept { return chan_; }

private:
    struct Ui {
        Ticket last{};
        infra::Tally refusals{};
        std::array<Ticket, kDepth> forgotten{};
        std::array<Chan::Loan, kDepth> held{};
    };

    void reap_() noexcept;

    [[nodiscard]] Ticket mint_() noexcept;

    const svc::Vfs& vfs_;

    Chan chan_;
    Ui ui_{};
};

}
