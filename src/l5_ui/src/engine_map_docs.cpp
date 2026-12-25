// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/engine_map_docs.h"

#include <algorithm>
#include <array>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "app/input/capture_hit.h"
#include "app/input/roster_entry.h"
#include "app/recents/ui_write_lane.h"
#include "app/recents/verdict_sinks.h"
#include "svc/config_snapshot.h"
#include "svc/input/advanced_map.h"
#include "svc/input/autofire_rules.h"
#include "svc/input/button_map.h"
#include "svc/input/device_identity.h"
#include "svc/input/gun_cal.h"
#include "svc/input/joy_bit.h"
#include "svc/input/key_layer.h"
#include "svc/input/map_store.h"

namespace mister::ui {

namespace {

using app::recents::UiWriteLane;
using svc::input::ButtonMap;
using svc::input::DeviceIdentity;
using svc::input::MapKind;
using svc::input::MapStore;

std::optional<ButtonMap> read_map(
    MapKind kind,
    std::string_view core,
    const DeviceIdentity& id,
    const MapSources& from,
    bool mod = false
) {
    if (from.writes) {
        const MapStore::Write names = MapStore::locate(core, id, kind, mod);
        const auto armed = from.writes->peek(names.rel);
        if (!armed)
            return std::nullopt;
        if (!armed->empty()) {
            ButtonMap map;
            map.kind = kind;
            map.blob.assign(armed->begin(), armed->end());
            return map;
        }

        if (from.writes->pending(names.rel))
            return std::nullopt;
    }
    if (!from.files)
        return std::nullopt;
    auto loaded = MapStore{*from.files}.load(core, id, kind, mod);
    if (!loaded)
        return std::nullopt;
    return std::move(*loaded);
}

bool arm_map(
    const ButtonMap& map,
    std::string_view core,
    const DeviceIdentity& id,
    UiWriteLane& writes,
    bool mod = false
) {
    const auto encoded = MapStore::encode(core, id, map, mod);
    return encoded
        && writes.arm(
            UiWriteLane::Target{.rel = encoded->rel, .retire = encoded->retire},
            encoded->bytes,
            app::recents::VerdictSink::Maps
        );
}

bool arm_forget(
    MapKind kind,
    std::string_view core,
    const DeviceIdentity& id,
    UiWriteLane& writes,
    bool mod = false
) {
    const MapStore::Write names = MapStore::locate(core, id, kind, mod);

    const std::string& other = names.port_copy.empty() ? names.retire : names.port_copy;
    return writes
        .arm_remove(
            UiWriteLane::Target{.rel = names.rel, .retire = other},
            app::recents::VerdictSink::Maps
        )
        .has_value();
}

}

bool forget_joystick_maps(
    const app::input::RosterEntry& device,
    std::string_view core,
    UiWriteLane& writes
) {
    const DeviceIdentity id = device.identity();
    bool ok = arm_forget(MapKind::Joystick, {}, id, writes, device.mod);
    if (!core.empty())
        ok = arm_forget(MapKind::Joystick, core, id, writes, device.mod) && ok;
    return ok;
}

bool forget_joymap(const app::input::CaptureHit& lock, std::string_view core, UiWriteLane& writes) {
    return !lock.id_clipped
        && arm_forget(MapKind::Joystick, core, lock.identity(), writes, lock.mod);
}

struct KbdRemapDoc::Impl {
    DeviceIdentity id{};
    svc::input::KeyRemap remap{};
    bool nameless = false;
};

KbdRemapDoc::KbdRemapDoc(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

KbdRemapDoc::KbdRemapDoc(KbdRemapDoc&&) noexcept = default;
KbdRemapDoc& KbdRemapDoc::operator=(KbdRemapDoc&&) noexcept = default;
KbdRemapDoc::~KbdRemapDoc() = default;

namespace {

svc::input::KeyRemap read_remap(const DeviceIdentity& id, const MapSources& from) {
    if (const std::optional<ButtonMap> map = read_map(MapKind::Keyboard, {}, id, from)) {
        if (auto decoded = svc::input::KeyRemap::decode(*map))
            return *decoded;
    }
    return {};
}

}

KbdRemapDoc KbdRemapDoc::load(const app::input::RosterEntry& device, const MapSources& from) {
    TASTY_SEAT_BODY(KbdRemapDoc);
    auto impl = std::make_unique<Impl>();
    impl->id = device.identity();
    impl->remap = read_remap(impl->id, from);
    return KbdRemapDoc{std::move(impl)};
}

KbdRemapDoc KbdRemapDoc::load(const app::input::CaptureHit& from_key, const MapSources& from) {
    TASTY_SEAT_BODY(KbdRemapDoc);
    auto impl = std::make_unique<Impl>();
    impl->id = from_key.identity();
    impl->nameless = from_key.id_clipped;
    if (!impl->nameless)
        impl->remap = read_remap(impl->id, from);
    return KbdRemapDoc{std::move(impl)};
}

bool KbdRemapDoc::forget(const app::input::RosterEntry& device, UiWriteLane& writes) {
    return arm_forget(MapKind::Keyboard, {}, device.identity(), writes);
}

bool KbdRemapDoc::forget(const app::input::CaptureHit& from_key, UiWriteLane& writes) {
    return !from_key.id_clipped && arm_forget(MapKind::Keyboard, {}, from_key.identity(), writes);
}

std::optional<svc::EvdevCode> KbdRemapDoc::target(svc::EvdevCode from) const noexcept {
    return impl_->remap.target(from);
}

bool KbdRemapDoc::set(svc::input::KeyRemap::Refresh entry) noexcept {
    return impl_->remap.set(entry);
}

void KbdRemapDoc::clear(svc::EvdevCode from) noexcept {
    impl_->remap.clear(from);
}

bool KbdRemapDoc::empty() const noexcept {
    return impl_->remap.empty();
}

bool KbdRemapDoc::save(UiWriteLane& writes) const {
    return !impl_->nameless && arm_map(impl_->remap.encode(), {}, impl_->id, writes);
}

struct GunCalDoc::Impl {
    DeviceIdentity id{};
    std::string core;
    svc::input::GunCal cal{};
};

GunCalDoc::GunCalDoc(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

GunCalDoc::GunCalDoc(GunCalDoc&&) noexcept = default;
GunCalDoc& GunCalDoc::operator=(GunCalDoc&&) noexcept = default;
GunCalDoc::~GunCalDoc() = default;

std::optional<GunCalDoc> GunCalDoc::of_corners(
    const app::input::RosterEntry& device,
    std::string_view core,
    Corners aims
) {
    auto impl = std::make_unique<Impl>();
    impl->id = device.identity();
    impl->core = std::string(core);
    impl->cal.x = svc::input::GunRange{.lo = aims.top_left.x, .hi = aims.bottom_right.x};
    impl->cal.y = svc::input::GunRange{.lo = aims.top_left.y, .hi = aims.bottom_right.y};
    if (!impl->cal.usable())
        return std::nullopt;
    return GunCalDoc{std::move(impl)};
}

bool GunCalDoc::forget(
    const app::input::RosterEntry& device,
    std::string_view core,
    UiWriteLane& writes
) {
    return arm_forget(MapKind::GunCal, core, device.identity(), writes);
}

bool GunCalDoc::save(UiWriteLane& writes) const {
    return arm_map(impl_->cal.encode(), impl_->core, impl_->id, writes);
}

struct AdvancedDoc::Impl {
    DeviceIdentity id{};
    std::string core;
    bool mod = false;
    svc::input::AdvancedMap map{};
    svc::input::AutofireRates rates{};
};

namespace {

using Codes = std::array<svc::EvdevCode, svc::input::kAdvancedCodes>;

std::vector<svc::EvdevCode> listed(const Codes& codes) {
    std::vector<svc::EvdevCode> out;
    for (const svc::EvdevCode c : codes) {
        if (c.is_unset())
            break;
        out.push_back(c);
    }
    return out;
}

Codes packed(std::span<const svc::EvdevCode> codes) noexcept {
    Codes out{};
    const std::size_t n = std::min(codes.size(), out.size());
    std::copy_n(codes.begin(), n, out.begin());
    return out;
}

}

AdvancedDoc::AdvancedDoc(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

AdvancedDoc::AdvancedDoc(AdvancedDoc&&) noexcept = default;
AdvancedDoc& AdvancedDoc::operator=(AdvancedDoc&&) noexcept = default;
AdvancedDoc::~AdvancedDoc() = default;

AdvancedDoc AdvancedDoc::load(
    const app::input::RosterEntry& device,
    std::string_view core,
    const MapSources& from,
    infra::OptRef<const svc::ConfigSnapshot> rates
) {
    TASTY_SEAT_BODY(AdvancedDoc);
    auto impl = std::make_unique<Impl>();
    impl->id = device.identity();
    impl->core = std::string(core);
    impl->mod = device.mod;

    if (rates) {
        impl->rates = svc::input::parse_autofire_rules(*rates).rates;
    } else {
        const auto defaults = std::make_unique<svc::ConfigSnapshot>();
        impl->rates = svc::input::parse_autofire_rules(*defaults).rates;
    }
    if (const std::optional<ButtonMap>
            map = read_map(MapKind::Advanced, core, impl->id, from, impl->mod)) {
        if (auto decoded = svc::input::AdvancedMap::decode(*map))
            impl->map = *decoded;
    } else if (!core.empty()) {

        if (const std::optional<ButtonMap> jk = read_map(MapKind::Gun, core, impl->id, from)) {
            if (auto converted = svc::input::AdvancedMap::from_jk(*jk))
                impl->map = *converted;
        }
    }
    return AdvancedDoc{std::move(impl)};
}

bool AdvancedDoc::forget(
    const app::input::RosterEntry& device,
    std::string_view core,
    UiWriteLane& writes
) {
    return arm_forget(MapKind::Advanced, core, device.identity(), writes, device.mod);
}

std::optional<svc::JoyMask> AdvancedDoc::button_mask(RowIndex index) noexcept {
    const std::optional<svc::input::JoyBit> bit = app::joy_bit_of(index);
    if (!bit)
        return std::nullopt;
    return bit->mask();
}

bool AdvancedDoc::used(svc::AdvancedSlot slot) const noexcept {
    return !impl_->map.at(slot).empty();
}

std::size_t AdvancedDoc::count() const noexcept {
    std::size_t rules = 0;
    for (const svc::input::AdvancedRule& r : impl_->map.rules)
        if (!r.empty())
            ++rules;
    return rules;
}

std::optional<svc::AdvancedSlot> AdvancedDoc::first_free() const noexcept {
    return impl_->map.first_free();
}

std::vector<svc::EvdevCode> AdvancedDoc::inputs(svc::AdvancedSlot slot) const {
    return listed(impl_->map.at(slot).inputs);
}

std::vector<svc::EvdevCode> AdvancedDoc::outputs(svc::AdvancedSlot slot) const {
    return listed(impl_->map.at(slot).outputs);
}

svc::JoyMask AdvancedDoc::buttons(svc::AdvancedSlot slot) const noexcept {
    return impl_->map.at(slot).buttons;
}

std::string AdvancedDoc::rate_label(svc::AdvancedSlot slot) const {
    return label_of(impl_->map.at(slot).autofire);
}

void AdvancedDoc::next_rate(svc::AdvancedSlot slot) noexcept {
    svc::input::AutofireRateIndex& rate = impl_->map.at(slot).autofire;
    rate = rate_after(rate);
}

void AdvancedDoc::prev_rate(svc::AdvancedSlot slot) noexcept {
    svc::input::AutofireRateIndex& rate = impl_->map.at(slot).autofire;
    rate = rate_before(rate);
}

bool AdvancedDoc::side_full(std::span<const svc::EvdevCode> codes) noexcept {
    return codes.size() >= svc::input::kAdvancedCodes;
}

std::optional<svc::AdvancedSlot> AdvancedDoc::record(svc::AdvancedSlot slot, Recording recorded) {
    svc::input::AdvancedRule rule = impl_->map.at(slot);
    rule.inputs = packed(recorded.chord);
    rule.outputs = packed(recorded.keys);
    if (used(slot)) {
        impl_->map.at(slot) = rule;
        return slot;
    }

    if (const std::optional<svc::AdvancedSlot> put = impl_->map.put(rule))
        return put;

    if (!rule.live())
        return std::nullopt;
    const std::optional<svc::AdvancedSlot> free = impl_->map.first_free();
    if (free)
        impl_->map.at(*free) = rule;
    return free;
}

svc::input::AdvancedRule AdvancedDoc::rule(svc::AdvancedSlot slot) const noexcept {
    return impl_->map.at(slot);
}

bool AdvancedDoc::store(
    std::optional<svc::AdvancedSlot> from,
    const svc::input::AdvancedRule& rule
) noexcept {
    return impl_->map.store(from, rule);
}

std::string AdvancedDoc::label_of(svc::input::AutofireRateIndex rate) const {
    return std::string(impl_->rates.at(rate).label.view());
}

svc::input::AutofireRateIndex AdvancedDoc::rate_after(
    svc::input::AutofireRateIndex rate
) const noexcept {
    return rate.next(impl_->rates.count);
}

svc::input::AutofireRateIndex AdvancedDoc::rate_before(
    svc::input::AutofireRateIndex rate
) const noexcept {
    return rate.prev(impl_->rates.count);
}

void AdvancedDoc::set_buttons(svc::AdvancedSlot slot, svc::JoyMask buttons) noexcept {
    impl_->map.at(slot).buttons = buttons;
}

void AdvancedDoc::erase(svc::AdvancedSlot slot) noexcept {
    impl_->map.erase(slot);
}

bool AdvancedDoc::save(UiWriteLane& writes) const {
    return arm_map(impl_->map.encode(), impl_->core, impl_->id, writes, impl_->mod);
}

}
