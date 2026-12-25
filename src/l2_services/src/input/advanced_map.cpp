// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/advanced_map.h"

#include <algorithm>
#include <span>
#include <utility>
#include <vector>

#include "infra/endian.h"
#include "infra/error.h"
#include "infra/span_cut.h"
#include "input_rules.h"
#include "svc/input/button_map.h"
#include "svc/input/device_identity.h"
#include "svc/input/device_report.h"
#include "svc/input/joy_bit.h"
#include "svc/input/key_event.h"
#include "svc/input/map_store.h"

namespace mister::svc::input {
namespace {

constexpr std::size_t kWordBytes = sizeof(std::uint32_t);
constexpr std::size_t kCodesBytes = kAdvancedCodes * sizeof(EvdevCode);
constexpr std::size_t kButtonsAt = 0;
constexpr std::size_t kOutputsAt = kButtonsAt + kWordBytes;
constexpr std::size_t kInputsAt = kOutputsAt + kCodesBytes;
constexpr std::size_t kRateAt = kInputsAt + kCodesBytes;
constexpr std::size_t kRuleBytes = kRateAt + kWordBytes;
static_assert(
    kRuleBytes * AdvancedSlot::kCount == map_spec(MapKind::Advanced).bytes,
    "32 stock advancedButtonMap rows of 24 bytes are the whole file"
);

constexpr std::size_t kCodesPerWord = kWordBytes / sizeof(EvdevCode);
static_assert(kAdvancedCodes % kCodesPerWord == 0, "the codes fill whole words");

constexpr std::size_t kJkWordBytes = sizeof(std::uint16_t);

constexpr EvdevCode kLastKeyClassCode{EvdevCode::kVirtualBase};

AdvancedCodes decode_codes(std::span<const std::byte, kCodesBytes> in) noexcept {
    AdvancedCodes out{};
    for (std::size_t at = 0; at < kAdvancedCodes; at += kCodesPerWord) {
        const PackedKeys pair = packed_keys_of(
            infra::load_le<std::uint32_t>(in.subspan(at * sizeof(EvdevCode)).first<kWordBytes>())
        );
        out[at] = pair.lo;
        out[at + 1] = pair.hi;
    }
    return out;
}

void encode_codes(std::span<std::byte, kCodesBytes> out, const AdvancedCodes& codes) noexcept {
    for (std::size_t at = 0; at < kAdvancedCodes; at += kCodesPerWord) {
        infra::store_le<std::uint32_t>(
            out.subspan(at * sizeof(EvdevCode)).first<kWordBytes>(),
            packed_word(PackedKeys{codes[at], codes[at + 1]})
        );
    }
}

std::optional<AdvancedRule> decode_rule(std::span<const std::byte, kRuleBytes> in) noexcept {
    const std::optional<AutofireRateIndex> rate = AutofireRateIndex::of_file_field(
        in.subspan<kRateAt, kWordBytes>()
    );
    if (!rate)
        return std::nullopt;
    return AdvancedRule{
        .buttons = JoyMask::load_le(in.subspan<kButtonsAt, kWordBytes>()),
        .outputs = decode_codes(in.subspan<kOutputsAt, kCodesBytes>()),
        .inputs = decode_codes(in.subspan<kInputsAt, kCodesBytes>()),
        .autofire = *rate,
    };
}

void encode_rule(std::span<std::byte, kRuleBytes> out, const AdvancedRule& rule) noexcept {
    rule.buttons.store_le(out.subspan<kButtonsAt, kWordBytes>());
    encode_codes(out.subspan<kOutputsAt, kCodesBytes>(), rule.outputs);
    encode_codes(out.subspan<kInputsAt, kCodesBytes>(), rule.inputs);
    rule.autofire.store_file_field(out.subspan<kRateAt, kWordBytes>());
}

template <class Each>
void each_code(const AdvancedCodes& codes, Each&& each) {
    for (std::size_t pos = 0; pos < codes.size() && !codes[pos].is_unset(); ++pos)
        each(codes[pos]);
}

std::span<const EvdevCode> listed(const AdvancedCodes& codes) noexcept {
    const auto end = std::ranges::find_if(codes, [](EvdevCode c) { return c.is_unset(); });
    return {codes.begin(), end};
}

bool same(const AdvancedCodes& a, const AdvancedCodes& b) noexcept {
    const auto set = [](EvdevCode c) {
        return !c.is_unset();
    };
    std::ptrdiff_t matches = 0;
    for (const EvdevCode code : b)
        if (set(code))
            matches += std::ranges::count(a, code);
    const std::ptrdiff_t b_count = std::ranges::count_if(b, set);
    return b_count == std::ranges::count_if(a, set) && matches == b_count;
}

bool chord_held(const AdvancedRule& rule, const HeldKeys& down) noexcept {
    bool all = true;
    each_code(rule.inputs, [&](EvdevCode code) { all = all && down.contains(code); });
    return all;
}

bool pressed_this_drain(const KeyEventBatch& keys, EvdevCode code) noexcept {
    for (std::size_t i = 0; i < keys.count(); ++i)
        if (keys.at(i) == KeyEvent{code, true})
            return true;
    return false;
}

}

bool AdvancedRule::empty() const noexcept {
    return !live() && outputs.front().is_unset();
}

std::optional<AdvancedSlot> AdvancedMap::first_free() const noexcept {
    for (std::size_t row = 0; row < rules.size(); ++row)
        if (rules[row].empty())
            return AdvancedSlot::at(row);
    return std::nullopt;
}

std::optional<AdvancedSlot> AdvancedMap::put(const AdvancedRule& rule) noexcept {
    if (!rule.acts())
        return std::nullopt;
    for (std::size_t row = 0; row < rules.size() && rules[row].live(); ++row) {
        if (!same(rules[row].inputs, rule.inputs))
            continue;
        rules[row] = rule;
        return AdvancedSlot::at(row);
    }
    const std::optional<AdvancedSlot> free = first_free();
    if (free)
        at(*free) = rule;
    return free;
}

bool AdvancedMap::store(std::optional<AdvancedSlot> from, const AdvancedRule& rule) noexcept {
    const AdvancedMap before = *this;
    if (!from) {
        (void)put(rule);
    } else if (rule.acts()) {
        at(*from) = rule;
    } else {
        erase(*from);
    }
    return *this != before;
}

void AdvancedMap::erase(AdvancedSlot slot) noexcept {
    const std::span<AdvancedRule> from = infra::affine::from_clamped(
        std::span<AdvancedRule>{rules},
        slot
    );
    if (from.empty())
        return;
    std::ranges::move(from.subspan(1), from.begin());
    rules.back() = AdvancedRule{};
}

Ex<AdvancedMap> AdvancedMap::decode(const ButtonMap& map) {
    if (map.kind != MapKind::Advanced || map.blob.size() != map_spec(MapKind::Advanced).bytes)
        return std::unexpected(infra::refused(Errc::bad_format));
    AdvancedMap out{};
    std::span<const std::byte> in = map.blob;
    for (AdvancedRule& rule : out.rules) {
        const std::optional<AdvancedRule> got = decode_rule(in.first<kRuleBytes>());
        if (!got)
            return std::unexpected(infra::refused(Errc::bad_format));
        rule = *got;
        in = in.subspan(kRuleBytes);
    }
    return out;
}

ButtonMap AdvancedMap::encode() const {
    ButtonMap out{
        .kind = MapKind::Advanced,
        .blob = std::vector<std::byte>(map_spec(MapKind::Advanced).bytes)
    };
    std::span<std::byte> dst = out.blob;
    for (const AdvancedRule& rule : rules) {
        encode_rule(dst.first<kRuleBytes>(), rule);
        dst = dst.subspan(kRuleBytes);
    }
    return out;
}

Ex<AdvancedMap> AdvancedMap::from_jk(const ButtonMap& jk) {
    if (jk.kind != MapKind::Gun || jk.blob.size() != map_spec(MapKind::Gun).bytes)
        return std::unexpected(infra::refused(Errc::bad_format));
    AdvancedMap out{};
    std::size_t row = 0;
    std::span<const std::byte> in = jk.blob;

    for (std::uint16_t key = 0; !in.empty() && row < out.rules.size(); ++key) {
        const EvdevCode to{infra::load_le<std::uint16_t>(in.first<kJkWordBytes>())};
        in = in.subspan(kJkWordBytes);
        if (to.is_unset())
            continue;
        AdvancedRule& rule = out.rules[row++];
        rule.inputs.front() = EvdevCode{key};
        rule.outputs.front() = to;
    }
    return out;
}

std::optional<AdvancedMap> load_advanced_map(
    const MapStore& maps,
    std::string_view core,
    const DeviceIdentity& id,
    bool mod
) {
    const Ex<ButtonMap> file = maps.load(core, id, MapKind::Advanced, mod);
    if (file) {
        Ex<AdvancedMap> map = AdvancedMap::decode(*file);
        if (!map)
            return std::nullopt;
        return *map;
    }

    if (file.error().code == Errc::bad_format || core.empty())
        return std::nullopt;
    const Ex<ButtonMap> jk = maps.load(core, id, MapKind::Gun, false);
    if (!jk)
        return std::nullopt;
    Ex<AdvancedMap> converted = AdvancedMap::from_jk(*jk);
    if (!converted)
        return std::nullopt;
    return *converted;
}

void AdvancedState::bind(std::optional<AdvancedMap> map) noexcept {
    bind(std::move(map), std::span<const PackedKeys>{});
}

void AdvancedState::bind(
    std::optional<AdvancedMap> map,
    std::span<const PackedKeys> wire
) noexcept {

    if (map_) {
        for (std::size_t row = 0; row < held_rules_.size(); ++row) {
            if (!held_rules_.test(row))
                continue;
            const AdvancedRule& rule = map_->rules[row];
            each_code(rule.outputs, [&](EvdevCode code) {
                if (is_key_class_(code))
                    release_due_ = release_due_.with_or_unchanged(code);
            });
            const std::span<const EvdevCode> chord = listed(rule.inputs);
            for (std::size_t pos = 0; pos < chord.size(); ++pos) {
                if (outs_[row].withheld.test(pos))
                    repress_due_ = repress_due_.with_or_unchanged(chord[pos]);
            }
        }
    }
    map_ = std::move(map);
    wire_.reset();
    if (!wire.empty()) {
        WireWords words{};
        JoyBit bit{};
        for (const PackedKeys pair : wire.first(std::min(wire.size(), kJoyWords))) {
            words[bit] = pair;
            bit = bit.next();
        }
        wire_ = words;
    }
    held_rules_.reset();
    outs_ = {};
    if (!map_)
        return;
    for (std::size_t row = 0; row < outs_.size(); ++row) {
        const AdvancedRule& rule = map_->rules[row];
        RuleOut& out = outs_[row];
        out.adds = rule.buttons;
        each_code(rule.outputs, [&](EvdevCode code) {
            out.adds = out.adds.with(buttons_of_(code));
        });
    }
}

JoyMask AdvancedState::buttons_of_(EvdevCode code) const noexcept {
    JoyMask mask{};
    if (!wire_ || code.is_unset())
        return mask;
    JoyBit bit{};
    for (const PackedKeys pair : *wire_) {
        if (pair.lo == code || pair.hi == code)
            mask = mask.with(bit.mask());
        bit = bit.next();
    }
    return mask;
}

bool AdvancedState::is_key_class_(EvdevCode code) const noexcept {
    return buttons_of_(code).empty() && code <= kLastKeyClassCode;
}

void AdvancedState::flush_due_(const HeldKeys& down, DeviceReport& report) noexcept {
    while (const std::optional<EvdevCode> code = release_due_.pop_lowest())
        report.keys.push(KeyEvent{*code, false});
    while (const std::optional<EvdevCode> code = repress_due_.pop_lowest())
        if (down.contains(*code))
            report.keys.push(KeyEvent{*code, true});
}

AdvancedState::WithheldInputs AdvancedState::make_(
    const AdvancedRule& rule,
    DeviceReport& report
) noexcept {
    WithheldInputs withheld{};
    const std::span<const EvdevCode> chord = listed(rule.inputs);
    for (std::size_t pos = 0; pos < chord.size(); ++pos) {
        if (!is_key_class_(chord[pos]) || pressed_this_drain(report.keys, chord[pos]))
            continue;
        report.keys.push(KeyEvent{chord[pos], false});
        withheld.set(pos);
    }
    each_code(rule.outputs, [&](EvdevCode code) {
        if (is_key_class_(code))
            report.keys.push(KeyEvent{code, true});
    });
    return withheld;
}

void AdvancedState::break_(
    const AdvancedRule& rule,
    WithheldInputs withheld,
    const HeldKeys& down,
    DeviceReport& report
) noexcept {
    const std::span<const EvdevCode> chord = listed(rule.inputs);
    for (std::size_t pos = 0; pos < chord.size(); ++pos) {
        if (withheld.test(pos) && down.contains(chord[pos]))
            report.keys.push(KeyEvent{chord[pos], true});
    }
    each_code(rule.outputs, [&](EvdevCode code) {
        if (is_key_class_(code))
            report.keys.push(KeyEvent{code, false});
    });
}

void AdvancedState::evaluate(const HeldKeys& down, DeviceReport& report) noexcept {
    flush_due_(down, report);
    JoyMask adds{};
    HeldKeys chord_keys{};
    if (map_) {
        for (std::size_t row = 0; row < map_->rules.size(); ++row) {
            const AdvancedRule& rule = map_->rules[row];
            if (!rule.live())
                break;
            const bool held = chord_held(rule, down);
            if (held != held_rules_.test(row)) {
                if (held) {
                    outs_[row].withheld = make_(rule, report);
                } else {
                    break_(rule, outs_[row].withheld, down, report);
                    outs_[row].withheld.reset();
                }
                held_rules_.set(row, held);
            }
            if (!held)
                continue;
            each_code(rule.inputs, [&](EvdevCode code) {
                chord_keys = chord_keys.with_or_unchanged(code);
            });
            const JoyMask rule_adds = outs_[row].adds;
            if (rule_adds.empty())
                continue;

            if (rule.autofire.is_off() || !report.fires.push(HeldFire{rule_adds, rule.autofire}))
                adds = adds.with(rule_adds);
        }
    }
    JoyMask plain = report.buttons;
    if (wire_ && !chord_keys.empty())
        plain = rules::mask_for(*wire_, down.without(chord_keys));
    const JoyMask published = plain.with(adds);
    report.buttons = published;
    report.buttons_changed = !(published == published_);
    published_ = published;
}

}
