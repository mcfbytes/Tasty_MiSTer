// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

#include "infra/enum_set.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "proto/types.h"
#include "svc/types.h"
#include "ui/ui_event.h"
#include "infra/tally.h"

namespace mister::os {
class IClock;
}

namespace mister::ui {

class KeyDecoder {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::chrono::milliseconds kDebounce{20};
    static constexpr std::chrono::milliseconds kRepeatDelay{500};
    static constexpr std::chrono::milliseconds kRepeatRate{50};

    enum class ModKey : std::uint8_t { LeftAlt, RightAlt, LeftWin, RightWin, kCount };

    explicit KeyDecoder(const os::IClock& clock) noexcept : clock_(&clock) {}

    void push_raw(proto::KeyCode code, UiButtonMask chord = {}) noexcept;

    void push_synth(proto::KeyCode code) noexcept;

    void reset() noexcept;

    void menu_release_withheld() noexcept;

    std::optional<UiEvent> pop() noexcept;

    void set_ini_select_mode(bool on) noexcept { ini_select_ = on; }

    bool ini_select_mode() const noexcept { return ini_select_; }

    void set_repeat_all(bool on) noexcept { repeat_all_ = on; }

    bool repeat_all() const noexcept { return repeat_all_; }

    void set_repeat_steps(bool on) noexcept { repeat_steps_ = on; }

    void set_menu_on_press(bool on) noexcept { menu_on_press_ = on; }

    bool pending() const noexcept { return !ring_.empty() || db_pending_.has_value(); }

    infra::Tally dropped() const noexcept { return dropped_; }

    std::uint16_t repeat_depth() const noexcept { return hold_cnt_; }

    static UiButtonMask decode(proto::KeyCode code, bool ini_select) noexcept;

    static bool repeatable(proto::KeyCode code) noexcept;

    [[nodiscard]] static constexpr bool is_make(proto::KeyCode code, svc::EvdevCode key) noexcept {
        return !code.is_release() && svc::EvdevCode::of(code) == key;
    }

private:
    static constexpr std::size_t kQueue = 32;

    struct QueuedKey {
        proto::KeyCode code{};
        bool synth = false;
        UiButtonMask chord{};
    };

    class KeyRing {
        TASTY_SEAT_EXEMPT(component);

    public:
        bool push(QueuedKey k) noexcept {
            bool dropped = false;
            if (count_ == kQueue) {
                head_ = (head_ + 1u) % kQueue;
                --count_;
                dropped = true;
            }
            queue_[(head_ + count_) % kQueue] = k;
            ++count_;
            return dropped;
        }

        [[nodiscard]] bool empty() const noexcept { return count_ == 0; }

        [[nodiscard]] std::size_t size() const noexcept { return count_; }

        [[nodiscard]] QueuedKey& head() noexcept { return queue_[head_]; }

        [[nodiscard]] const QueuedKey& head() const noexcept { return queue_[head_]; }

        QueuedKey take() noexcept {
            const QueuedKey k = queue_[head_];
            head_ = (head_ + 1u) % kQueue;
            --count_;
            return k;
        }

    private:
        std::array<QueuedKey, kQueue> queue_{};
        std::size_t head_ = 0;
        std::size_t count_ = 0;
    };

    void enqueue(QueuedKey key) noexcept;

    void note_modifier_(proto::KeyCode code) noexcept;
    [[nodiscard]] UiButtonMask held_mods_() const noexcept;

    std::optional<UiEvent> menu_edge_(
        std::optional<UiEvent> ev,
        UiButtonMask chord,
        bool first
    ) noexcept;

    std::optional<UiEvent> deliver_(
        const QueuedKey& key,
        os::RawMonotonicClock::time_point now,
        bool first
    ) noexcept;

    std::optional<UiEvent> accept_(
        const QueuedKey& key,
        os::RawMonotonicClock::time_point now
    ) noexcept;

    const os::IClock* clock_;
    KeyRing ring_;
    bool ini_select_ = false;
    bool repeat_all_ = false;
    bool repeat_steps_ = false;
    bool menu_on_press_ = false;
    bool menu_spent_ = false;
    infra::EnumSet<ModKey> mod_down_{};
    infra::Tally dropped_{};

    proto::KeyCode last_seen_{};
    std::optional<QueuedKey> db_pending_;
    os::RawMonotonicClock::time_point db_at_{};
    os::RawMonotonicClock::time_point repeat_at_{};
    std::uint16_t hold_cnt_ = 0;
};

}
