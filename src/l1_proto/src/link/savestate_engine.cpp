// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/savestate_engine.h"

#include <array>
#include <cstddef>
#include <span>
#include <utility>

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/prelude.h"

namespace mister::proto::link {

namespace {

enum : std::uint64_t {
    kHeaderWords = 2,
    kDwordBytes = 4,
};

struct SlotNameRow {
    StateSlot slot;
    const char* name;
};

constexpr auto kSlotNameRows = std::to_array<SlotNameRow>({
    {StateSlot{0}, "savestate-0"},
    {StateSlot{1}, "savestate-1"},
    {StateSlot{2}, "savestate-2"},
    {StateSlot{3}, "savestate-3"},
});
static_assert(kSlotNameRows.size() == SaveStateEngine::kSlots, "one name per state slot");

constexpr infra::IndexedArray<const char*, SaveStateEngine::kSlots, StateSlot> make_slot_names() {
    infra::IndexedArray<const char*, SaveStateEngine::kSlots, StateSlot> names{};
    for (const SlotNameRow& row : kSlotNameRows)
        names[row.slot] = row.name;
    return names;
}

constexpr auto kSlotNames = make_slot_names();

bool exceeds_four_slot_span(const SaveStateDecl& ss, hal::FabricSpan aperture) noexcept {
    if (aperture.empty())
        return false;
    const hal::FabricAddr span_end = ss.base.advanced(ss.size * SaveStateEngine::kSlots);

    return span_end < ss.base || span_end >= aperture.end;
}

}

bool SaveStateEngine::window_valid(const SaveStateDecl& ss) const noexcept {
    return ss.within(aperture_.fabric_span());
}

Ex<void> SaveStateEngine::arm(const SaveTarget& target) {

    std::optional<SaveStateName> name = SaveStateName::of(target);
    if (!name) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }
    files_ = std::move(*name);
    armed_ = true;
    return {};
}

void SaveStateEngine::disarm() noexcept {
    armed_ = false;
}

std::string SaveStateEngine::path_for(StateSlot slot) const {
    return files_.path(slot);
}

Ex<hal::ApertureRegion> SaveStateEngine::region_for(const SaveStateDecl& ss, StateSlot slot) const {
    return slot_region(aperture_, ss, slot);
}

Ex<hal::ApertureRegion> SaveStateEngine::slot_region(
    const hal::FpgaAperture& aperture,
    const SaveStateDecl& ss,
    StateSlot slot
) {
    const std::optional<os::PhysAddr> base = ss.base.physical_in(aperture);
    if (!base)
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), slot.digit()});
    auto region = aperture.resolve(base->advanced(slot.offset(ss.size)), ss.size, kSlotNames[slot]);
    if (!region)
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), slot.digit()});
    return region;
}

Ex<void> SaveStateEngine::map_slots(const SaveStateDecl& ss, const Environment& env, bool remap) {
    for (const StateSlot slot : kStateSlots) {
        if (remap)
            shadows_[slot].region.reset();
        auto region = region_for(ss, slot);
        if (!region) {

            shadows_[slot].drop();
            continue;
        }
        auto m = env.map.map(*region);
        if (!m) {

            drop_slots();
            return std::unexpected(m.error());
        }
        shadows_[slot].region = std::move(*m);
    }
    return {};
}

void SaveStateEngine::drop_slots() noexcept {
    for (auto& shadow : shadows_)
        shadow.drop();
    mapped_ = false;

    window_ = SaveStateDecl{};
}

Ex<void> SaveStateEngine::attach(const SaveStateDecl& ss, const Environment& env) {
    if (!armed_) {

        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 1});
    }
    if (!window_valid(ss)) {
        return std::unexpected(Error{Errc::bad_confstr, ERR_SITE(), ss.size});
    }
    if (ss.size < kHeaderBytes) {

        return std::unexpected(Error{Errc::bad_confstr, ERR_SITE(), ss.size});
    }

    if (exceeds_four_slot_span(ss, aperture_.fabric_span()))
        span_warnings_.add();

    if (auto m = map_slots(ss, env, mapped_); !m)
        return m;
    window_ = ss;
    mapped_ = true;
    for (auto& shadow : shadows_)
        shadow.rearm();
    ever_attached_ = true;
    return {};
}

Ex<void> SaveStateEngine::rebind(const SaveStateDecl& ss, const Environment& env) {
    if (!ever_attached_) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 2});
    }
    if (!window_valid(ss) || ss.size < kHeaderBytes) {
        return std::unexpected(Error{Errc::bad_confstr, ERR_SITE(), ss.size});
    }

    if (exceeds_four_slot_span(ss, aperture_.fabric_span()))
        span_warnings_.add();
    if (auto m = map_slots(ss, env, mapped_); !m)
        return m;
    window_ = ss;
    mapped_ = true;
    for (auto& shadow : shadows_)
        shadow.rearm();
    return {};
}

Ex<void> SaveStateEngine::scan_slots(const Environment& env) {
    std::optional<Error> first_error;

    for (const StateSlot slot : kStateSlots) {
        Shadow& shadow = shadows_[slot];
        if (!shadow.region)
            continue;
        auto& mem = *shadow.region;

        const std::uint32_t curcnt = mem.load_acquire(kCounterWord);
        const std::uint32_t dwords = mem.load_acquire(kSizeWord);
        if (curcnt == shadow.counter)
            continue;

        shadow.counter = curcnt;
        if (dwords == 0u)
            continue;

        const std::uint64_t bytes = (std::uint64_t{dwords} + kHeaderWords) * kDwordBytes;
        if (bytes > std::uint64_t{window_.size})
            continue;

        if (env.toast)
            env.toast->on_save(slot);

        auto w = mem.file_out(
            infra::ByteOffset{0},
            infra::ByteCount::of(bytes),
            [&](std::span<const std::byte> payload) {
                return env.files.write_all_sync(path_for(slot), payload);
            }
        );
        if (!w) {

            write_failures_.add();
            if (!first_error)
                first_error = w.error();
            continue;
        }
        saves_written_.add();
    }

    if (first_error)
        return std::unexpected(*first_error);
    return {};
}

Ex<void> SaveStateEngine::poll(const Environment& env) {
    if (!mapped_ || !armed_)
        return {};

    const os::RawMonotonicClock::time_point now = clock_.now();
    if (next_scan_ && now < *next_scan_)
        return {};
    next_scan_ = now + kScanPeriod;

    return scan_slots(env);
}

Ex<void> SaveStateEngine::detach(const Environment& env) {
    Ex<void> result{};

    if (mapped_ && armed_)
        result = scan_slots(env);

    drop_slots();
    armed_ = false;
    window_ = SaveStateDecl{};
    next_scan_.reset();
    return result;
}

}
