// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/n64/n64_detect.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "infra/parse_int.h"

namespace mister::cores::n64 {

namespace {

[[nodiscard]] std::uint8_t hex_to_dec(char c) noexcept {
    return infra::digit_value(c, infra::Radix::Hex).value_or(0);
}

[[nodiscard]] bool pad_is_pinned(PadType p) noexcept {
    return p == PadType::Snac || p == PadType::Keyboard || p == PadType::Mouse;
}

[[nodiscard]] FeatureSet pak_features(const decltype(RomFacts::controllers)& controllers) noexcept {
    constexpr std::uint8_t kRumblePak = 0x01;
    constexpr std::uint8_t kControllerPak = 0x02;
    constexpr std::uint8_t kTransferPak = 0x03;
    FeatureSet out;
    if (std::ranges::contains(controllers, kRumblePak))
        out.add(Tag::Rpak);
    if (std::ranges::contains(controllers, kControllerPak))
        out.add(Tag::Cpak);

    if (controllers.front() == kTransferPak)
        out.add(Tag::Tpak);
    return out;
}

[[nodiscard]] bool names_a_cart(std::string_view id) noexcept {
    constexpr std::size_t kLetters = 4;
    return id.size() == kCartIdChars
        && id.substr(1, 2) != "ED"
        && !id.substr(0, kLetters).contains('?');
}

}

DetectOutcome DetectLadder::run(const RomFacts& facts, LoadFacts& slab) {
    detected_ = lookup_and_apply_(slab, DbKey::md5(facts.header_md5.view()));
    if (detected_.none())
        detected_ = lookup_and_apply_(slab, DbKey::md5(facts.file_md5.view()));
    if (detected_.none() && cart_id_lookupable(facts.cart_id.view())) {
        detected_ = lookup_and_apply_(slab, DbKey::cart_id(facts.cart_id.view()));
    }
    DetectOutcome out{};
    if (detected_.none()) {
        if (apply_homebrew_(facts, slab)) {
            out.homebrew = true;
            detected_ = DetectFlags{}.with(DetectFlag::Db);
        } else if (slab.options().auto_detect()) {
            apply_unknown_defaults_(facts, slab);
        }
    }

    if (!detected_.has(DetectFlag::Region)) {
        const std::string_view id = facts.cart_id.view();
        const char region = id.size() > 3 ? id[3] : '\0';
        const auto d = detect_from_bootcode(region, facts.bootcode);
        apply_ipl3_(slab, d, detected_);
    }
    out.detected = detected_;
    return out;
}

DetectFlags DetectLadder::lookup_and_apply_(LoadFacts& slab, const DbKey& key) {
    const auto match = reader_.scan(key);
    if (!match)
        return {};
    match_ = match;
    if (match->tags)
        apply_tags_(slab, *match->tags);
    return detect_level(*match, slab.options().auto_detect());
}

void DetectLadder::apply_tags_(LoadFacts& slab, const DbTags& t) {
    if (!slab.options().auto_detect())
        return;
    if (t.system != SystemType::Unknown) {
        slab.set_system(t.system);
    }
    if (t.cic != Cic::Unknown) {
        slab.set_cic(t.cic);
    }
    for (const FeatureRow& row : kFeatureRows)
        slab.set_flag(row.field, t.features.has(row.tag));
    slab.set_cart_save_type(t.save_type);

    if (slab.options().auto_pak() && !pad_is_pinned(slab.options().controller(PadPort::P1))) {
        slab.set_controller(PadPort::P1, t.preferred_pad);
    }
}

bool DetectLadder::apply_homebrew_(const RomFacts& facts, LoadFacts& slab) {
    const std::string_view id = facts.cart_id.view();
    if (id.size() < kCartIdChars)
        return false;
    if (id[1] != 'E' || id[2] != 'D')
        return false;

    if (!slab.options().auto_detect())
        return false;

    switch (hex_to_dec(id[4])) {
        case 1:
            slab.set_cart_save_type(MemoryType::Eeprom512);
            break;
        case 2:
            slab.set_cart_save_type(MemoryType::Eeprom2k);
            break;
        case 3:
            slab.set_cart_save_type(MemoryType::Sram32k);
            break;
        case 4:
            slab.set_cart_save_type(MemoryType::Sram96k);
            break;
        case 5:
            slab.set_cart_save_type(MemoryType::Flash128k);
            break;
        default:
            slab.set_cart_save_type(MemoryType::None);
            break;
    }

    const auto& cs = facts.controllers;
    FeatureSet features = pak_features(cs);
    if ((hex_to_dec(id[5]) & 1u) != 0u)
        features.add(Tag::Rtc);

    for (const FeatureRow& row : kFeatureRows)
        if (row.from_header)
            slab.set_flag(row.field, features.has(row.tag));

    if (!slab.options().auto_pak())
        return true;

    for (const PadPort port : kPadPorts) {
        const std::uint8_t want = cs[port_index(port)];
        if (want == 0)
            continue;
        if (pad_is_pinned(slab.options().controller(port)))
            continue;
        if (want < 0x80) {
            const PadType p = want == 0x01              ? PadType::PadWithRpak
                : want == 0x02                          ? PadType::PadWithCpak
                : (want == 0x03 && port == PadPort::P1) ? PadType::PadWithTpak
                                                        : PadType::Pad;
            slab.set_controller(port, p);
        } else if (want == 0xff) {
            slab.set_controller(port, PadType::Unplugged);
        }
    }
    return true;
}

void DetectLadder::apply_unknown_defaults_(const RomFacts& facts, LoadFacts& slab) {

    const FeatureSet features = pak_features(facts.controllers);
    for (const FeatureRow& row : kFeatureRows)
        slab.set_flag(row.field, features.has(row.tag));
    slab.set_cart_save_type(MemoryType::None);
}

void DetectLadder::apply_ipl3_(LoadFacts& slab, const Ipl3Detect& d, DetectFlags& detected) {
    if (!slab.options().auto_detect()) {

        detected = detected.with(DetectFlag::Region);
        return;
    }
    slab.set_system(d.system);
    slab.set_cic(d.cic);
    if (d.known_signature)
        detected = detected.with(DetectFlag::Region);
}

void DetectLadder::compose_info(const RomFacts& facts, const LoadFacts& slab, bool patched) {
    if (!slab.options().auto_detect())
        return;
    info_.clear();

    const auto app = [&](std::string_view s) {
        (void)info_.append(s);
    };

    app("Auto-detect:");

    const std::string_view id = facts.cart_id.view();
    if (names_a_cart(id)) {
        char line[40]{};
        const int n = std::snprintf(
            line,
            sizeof line,
            "\n[%.4s] v.%u.%u",
            facts.cart_id.c_str(),
            hex_to_dec(id[4]) + 1u,
            hex_to_dec(id[5])
        );
        if (n > 0)
            app(std::string_view(line, static_cast<std::size_t>(n)));
    }
    if (!facts.internal_name.empty()) {
        app("\n\"");
        app(facts.internal_name.view());
        app("\"");
    }

    app("\nRegion: ");
    app(system_text(slab.options().system()));
    app(" (");
    app(detected_.has(DetectFlag::Region) ? cic_text(slab.options().cic())
                                          : std::string_view{"Unknown CIC"});
    app(")");

    if (!detected_.has(DetectFlag::Db)) {
        app("\nROM missing from database.\nYou might not be able to save.");
    } else {
        const MemoryType save = slab.options().cart_save_type();
        if (save != MemoryType::None) {
            app("\nSave Type: ");
            app(save_type_text(save));
        }
        for (const FeatureRow& row : kFeatureRows)
            if (slab.options().flag(row.field))
                app(row.info);
        if (patched)
            app("\nPatched \x96");
    }
}

}
