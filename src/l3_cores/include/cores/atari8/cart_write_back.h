// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "cores/atari8/atari8_address.h"
#include "cores/atari8/cart_flash.h"
#include "cores/atari8/cart_match.h"
#include "cores/atari8/cart_selects.h"
#include "cores/atari8/cart_slot.h"
#include "cores/load_notice.h"
#include "infra/byte_count.h"
#include "infra/endian.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/mailbox_act.h"
#include "proto/mailbox_result.h"
#include "proto/mailbox_run.h"
#include "proto/types.h"
#include "svc/file.h"

namespace mister::cores::atari8 {

struct CarChecksum {
    TASTY_SEAT_EXEMPT(component);

    std::uint32_t v = 0;

    void add(std::span<const std::byte> bytes) noexcept {
        for (const std::byte b : bytes)
            v += std::to_integer<std::uint32_t>(b);
    }

    void store_be(std::span<std::byte, 4> out) const noexcept {
        infra::store_be<std::uint32_t>(out, v);
    }

    friend constexpr bool operator==(CarChecksum, CarChecksum) = default;
};

class CartWriteBack {
    TASTY_SEAT_RESIDENT(Pcm);

public:
    using ActBytes = std::span<std::byte, proto::kMailboxActBytes>;
    using NotBefore = proto::MailboxAct::NotBefore;

    struct Held {
        std::unique_ptr<svc::IFile> file;
        CartMatch match{};
        bool writable = false;
        proto::FileSize reach{};
    };

    enum class Phase : std::uint8_t { Idle, Poll, MoveRead, MoveWrite, MoveClear, Save };

    void begin_core() noexcept;

    void reset() noexcept;

    void landing(CartSlot slot) noexcept;

    void landing_refused(CartSlot slot) noexcept;

    void hold(CartSlot slot, Held held) noexcept;

    void drop(CartSlot slot) noexcept;

    void deselect() noexcept;

    [[nodiscard]] CartSelects selects() const noexcept;

    void ask_boot(CartSlot slot) noexcept;

    [[nodiscard]] bool take_boot() noexcept;

    [[nodiscard]] ServantNotice take_notice() noexcept;

    [[nodiscard]] infra::Tally saves_failed() const noexcept;

    [[nodiscard]] bool busy() const noexcept;

    [[nodiscard]] bool saving() const noexcept;

    [[nodiscard]] std::optional<infra::Percent> save_in_hand() const noexcept;

    [[nodiscard]] proto::MailboxAct next(ActBytes bytes, NotBefore now) noexcept;
    void settled(const proto::MailboxResult& result, ActBytes bytes, NotBefore now) noexcept;

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

    static constexpr std::chrono::milliseconds kPollPeriod{5};
    static constexpr std::chrono::milliseconds kAutosaveQuiet{2000};

private:
    struct Bay {
        std::optional<Held> held{};
        bool selected = false;
        bool written = false;
        bool retry = false;
        bool overlaid = false;
    };

    struct Stretch {
        Atari8Address from{};
        proto::FileSize want{};
        std::vector<std::byte> bytes{};

        [[nodiscard]] static Stretch of(Atari8Address from, proto::FileSize want);
        [[nodiscard]] proto::FileSize home() const noexcept;

        [[nodiscard]] bool whole() const noexcept { return home() >= want; }

        [[nodiscard]] infra::Percent share_home() const noexcept;

        [[nodiscard]] infra::ByteCount next_length() const noexcept;
        [[nodiscard]] proto::MailboxAct next_read() const noexcept;
        void take(std::span<const std::byte> act_bytes);
    };

    struct Save {
        CartSlot slot = CartSlot::First;
        std::unique_ptr<svc::IFile> file{};
        proto::FileOffset at{};
        bool car = false;
        bool announce = false;
        Stretch image{};
    };

    [[nodiscard]] Bay& bay_(CartSlot slot) noexcept;
    [[nodiscard]] bool moving_now_() const noexcept;
    [[nodiscard]] bool polls_() const noexcept;
    void polled_(CartFlash flash, NotBefore now) noexcept;
    void read_flash_(CartFlash flash, NotBefore now) noexcept;

    void overlay_(CartSlot landed, std::optional<proto::FileSize> reach) noexcept;

    [[nodiscard]] std::optional<CartSlot> due_(bool asked) const noexcept;
    void start_save_(bool asked) noexcept;
    void fail_save_() noexcept;
    [[nodiscard]] std::optional<Save> save_of_(CartSlot slot) noexcept;

    [[nodiscard]] bool write_save_() noexcept;
    void end_save_() noexcept;
    void refused_() noexcept;
    [[nodiscard]] proto::MailboxAct move_act_(ActBytes bytes) const noexcept;

    Bay first_{};
    Bay second_{};
    Phase phase_ = Phase::Idle;
    NotBefore next_poll_{};
    NotBefore quiet_at_{};
    std::optional<CartSlot> boot_asked_{};
    bool boot_owed_ = false;
    std::optional<CartSlot> landing_{};
    bool save_asked_ = false;
    ServantNotice owed_ = ServantNotice::None;
    infra::Tally failed_{};

    CartSlot moving_ = CartSlot::First;
    Stretch eeprom_{};
    proto::FileSize moved_{};
    std::optional<Save> save_{};
};

}
