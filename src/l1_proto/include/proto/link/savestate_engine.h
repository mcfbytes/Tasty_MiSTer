// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "hal/aperture_region.h"
#include "infra/prelude.h"
#include "hal/fpga_aperture.h"
#include "hal/fpga_memory.h"
#include "proto/save_state_decl.h"
#include "proto/types.h"
#include "proto/save_state_name.h"
#include "proto/state_slot.h"

namespace mister::proto::link {

class SaveStateEngine {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr unsigned kSlots = kStateSlots.size();

    static constexpr std::size_t kHeaderBytes = 8;
    static constexpr hal::WordOffset kCounterWord{0};
    static constexpr hal::WordOffset kSizeWord{1};

    static constexpr std::uint32_t kSentinel = std::numeric_limits<std::uint32_t>::max();

    static constexpr std::chrono::nanoseconds kScanPeriod{std::chrono::seconds{1}};

    class ISaveStateFiles {
    public:
        virtual ~ISaveStateFiles() = default;

        [[nodiscard]] virtual Ex<std::size_t> read_at(
            std::string_view path,
            FileOffset at,
            std::span<std::byte> dst
        ) = 0;

        [[nodiscard]] virtual Ex<void> write_all_sync(
            std::string_view path,
            std::span<const std::byte> src
        ) = 0;

    protected:
        ISaveStateFiles() = default;
        ISaveStateFiles(const ISaveStateFiles&) = default;
        ISaveStateFiles& operator=(const ISaveStateFiles&) = default;
    };

    class ISaveToast {
    public:
        virtual ~ISaveToast() = default;

        virtual void on_save(StateSlot slot) = 0;

    protected:
        ISaveToast() = default;
        ISaveToast(const ISaveToast&) = default;
        ISaveToast& operator=(const ISaveToast&) = default;
    };

    class ISlotMap {
    public:
        virtual ~ISlotMap() = default;

        [[nodiscard]] virtual Ex<hal::FpgaMemory> map(const hal::ApertureRegion& r) = 0;

    protected:
        ISlotMap() = default;
        ISlotMap(const ISlotMap&) = default;
        ISlotMap& operator=(const ISlotMap&) = default;
    };

    struct Environment {
        TASTY_SEAT_EXEMPT(component);
        ISaveStateFiles& files;
        ISlotMap& map;
        infra::OptRef<ISaveToast> toast{};
    };

    SaveStateEngine(hal::FpgaAperture aperture, const os::IClock& clock) noexcept
        : aperture_(aperture),
          clock_(clock) {}

    SaveStateEngine(const SaveStateEngine&) = delete;
    SaveStateEngine& operator=(const SaveStateEngine&) = delete;

    [[nodiscard]] Ex<void> arm(const SaveTarget& target);
    void disarm() noexcept;

    bool armed() const noexcept { return armed_; }

    [[nodiscard]] Ex<void> attach(const SaveStateDecl& ss, const Environment& env);

    [[nodiscard]] Ex<void> rebind(const SaveStateDecl& ss, const Environment& env);

    [[nodiscard]] Ex<void> poll(const Environment& env);

    [[nodiscard]] Ex<void> detach(const Environment& env);

    bool window_valid(const SaveStateDecl& ss) const noexcept;

    [[nodiscard]] Ex<hal::ApertureRegion> region_for(const SaveStateDecl& ss, StateSlot slot) const;

    [[nodiscard]] static Ex<hal::ApertureRegion> slot_region(
        const hal::FpgaAperture& aperture,
        const SaveStateDecl& ss,
        StateSlot slot
    );

    bool mapped() const noexcept { return mapped_; }

    const SaveStateDecl& window() const noexcept { return window_; }

    infra::Tally saves_written() const noexcept { return saves_written_; }

    infra::Tally write_failures() const noexcept { return write_failures_; }

    infra::Tally span_warnings() const noexcept { return span_warnings_; }

    hal::FpgaAperture aperture() const noexcept { return aperture_; }

private:
    friend struct SaveStateEngineTestAccess;

    [[nodiscard]] Ex<void> map_slots(const SaveStateDecl& ss, const Environment& env, bool remap);

    [[nodiscard]] Ex<void> scan_slots(const Environment& env);
    void drop_slots() noexcept;
    std::string path_for(StateSlot slot) const;

    hal::FpgaAperture aperture_;
    const os::IClock& clock_;
    SaveStateDecl window_{};

    struct Shadow {
        TASTY_SEAT_EXEMPT(component);
        std::optional<hal::FpgaMemory> region;
        std::uint32_t counter = 0;

        void rearm() noexcept { counter = kSentinel; }

        void drop() noexcept {
            region.reset();
            rearm();
        }
    };

    infra::IndexedArray<Shadow, kSlots, StateSlot> shadows_{};

    SaveStateName files_;
    bool armed_ = false;
    bool mapped_ = false;

    bool ever_attached_ = false;

    std::optional<os::RawMonotonicClock::time_point> next_scan_;
    infra::Tally saves_written_{};
    infra::Tally write_failures_{};
    infra::Tally span_warnings_{};
};

}
