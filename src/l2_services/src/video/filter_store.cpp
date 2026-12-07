// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/filter_store.h"

#include "svc/video/filter_bank.h"
#include "svc/video/filter_kernel.h"
#include "svc/filter_send_plan.h"
#include "svc/video/filter_set.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "proto/link/link.h"
#include "svc/card_dirs.h"
#include "svc/text_lines.h"
#include "svc/video/built_filter_set.h"
#include "svc/vfs.h"

namespace mister::svc::video {

Ex<void> ScalerSlotMode::write_to(proto::link::Link& link) const {
    return link.write_byte(v);
}

namespace {

bool scale_phases(FilterPhase* out, const FilterPhase* in, int in_count) {
    if (in_count == 0)
        return false;
    const int dup = static_cast<int>(kFilterPhases) / in_count;
    if (in_count * dup != static_cast<int>(kFilterPhases))
        return false;
    for (int i = 0; i < in_count; ++i) {
        for (int j = 0; j < dup; ++j) {
            out[i * dup + j] = in[i];
        }
    }
    return true;
}

std::vector<std::byte> read_file(const Vfs& vfs, std::string_view path) {
    auto f = vfs.open(path, OpenMode::ReadWhole);
    if (!f)
        return {};
    auto sz = (*f)->size();
    if (!sz)
        return {};
    std::vector<std::byte> buf = sz->zeroed<std::vector<std::byte>>();
    proto::FileOffset at = proto::kFileStart;
    while (sz->holds(at)) {
        auto n = (*f)->read_at(at, infra::affine::from(std::span<std::byte>(buf), at));
        if (!n || n->empty())
            return {};
        at += proto::FileSize::of(*n);
    }
    return buf;
}

}

bool same_digest(const FilterBank& a, const FilterBank& b) noexcept {
    if (a.digest_valid != b.digest_valid)
        return false;

    if (!a.digest_valid)
        return true;
    return a.is_adaptive == b.is_adaptive && a.phases == b.phases && a.adaptive == b.adaptive;
}

FilterParse parse_video_filter(std::string_view text) {
    FilterParse parsed{};

    std::array<FilterPhase, kFilterPhases * 2> phases{};
    int count = 0;
    bool is_adaptive = false;
    int scale = 2;

    std::string buf(text);
    buf.push_back('\0');
    TextLines cursor{buf.data(), buf.data() + buf.size() - 1};
    while (const char* line = cursor.next()) {
        if (count == 0 && infra::ieq(line, "adaptive")) {
            is_adaptive = true;
            continue;
        }
        if (count == 0 && infra::ieq(line, "10bit")) {
            scale = 1;
            continue;
        }
        int phase[4];
        const int n = std::sscanf(line, "%d,%d,%d,%d", &phase[0], &phase[1], &phase[2], &phase[3]);
        if (n == 4) {

            if (count
                >= (is_adaptive ? static_cast<int>(kFilterPhases) * 2
                                : static_cast<int>(kFilterPhases))) {
                parsed.outcome = FilterParseOutcome::OverCap;
                return parsed;
            }
            for (std::size_t k = 0; k < 4; ++k) {
                phases[static_cast<std::size_t>(count)].t[k] = static_cast<std::int16_t>(
                    phase[k] * scale
                );
            }
            ++count;
        }
    }

    FilterBank& out = parsed.bank;
    bool valid = false;
    if (is_adaptive) {
        out.is_adaptive = true;
        valid = scale_phases(out.phases.data(), phases.data(), count / 2);
        valid = valid && scale_phases(out.adaptive.data(), phases.data() + count / 2, count / 2);
    } else if (count == 32) {

        valid = scale_phases(out.phases.data(), phases.data(), 16);
    } else {
        valid = scale_phases(out.phases.data(), phases.data(), count);
    }

    if (!valid) {
        out.is_adaptive = false;
        const FilterPhase nn[2] = {FilterPhase{{0, 256, 0, 0}}, FilterPhase{{0, 0, 256, 0}}};
        (void)scale_phases(out.phases.data(), nn, 2);
        parsed.outcome = FilterParseOutcome::NearestNeighbour;
    }
    out.digest_valid = true;
    return parsed;
}

FilterBank nearest_neighbour_bank() {
    FilterBank b{};
    const FilterPhase nn[2] = {FilterPhase{{0, 256, 0, 0}}, FilterPhase{{0, 0, 256, 0}}};
    (void)scale_phases(b.phases.data(), nn, 2);
    b.digest_valid = true;
    return b;
}

ScalerSlots<ScalerSlot> decode_scaler_cfg(
    std::span<const std::byte> blob,
    const ScalerSeeds& seeds
) {
    return decode_scaler_cfg(blob, seeds, ScalerSlots<ScalerSlot>{});
}

ScalerSlots<ScalerSlot> decode_scaler_cfg(
    std::span<const std::byte> blob,
    const ScalerSeeds& seeds,
    const ScalerSlots<ScalerSlot>& base
) {
    ScalerSlots<ScalerSlot> out{};
    if (!blob.empty()) {

        constexpr std::size_t kStride = 1 + kScalerNameCap;
        for (const ScalerSlotIndex slot : kScalerSlotOrder) {
            const std::size_t at = slot.offset(kStride);
            if (at < blob.size())
                out[slot].mode = ScalerSlotMode::of(blob[at]);
            const std::size_t name_at = at + 1;
            if (name_at >= blob.size())
                continue;

            const std::string_view field = infra::as_text(
                blob.subspan(name_at, std::min(kScalerNameCap, blob.size() - name_at))
            );
            (void)out[slot].name.assign(field.substr(0, field.find('\0')));
        }

        if (!out[ScalerSlotIndex::of(VFilter::Horz)].mode.legal())
            out = {};
        return out;
    }
    out = base;
    for (const ScalerSlotIndex slot : kScalerSlotOrder) {
        const std::string_view seed = seeds[slot];
        if (seed.empty())
            continue;
        (void)out[slot].name.assign(seed);
        out[slot].mode = ScalerSlotMode::from_file();
    }
    return out;
}

void write_named_record(
    std::span<std::byte> record,
    std::byte lead,
    std::string_view name
) noexcept {
    if (record.empty())
        return;
    record.front() = lead;
    const std::span<std::byte> field = record.subspan(1);
    const std::span<const char> text{name.data(), std::min(name.size(), field.size())};
    std::ranges::copy(std::as_bytes(text), field.begin());
}

std::string_view config_record_name(std::span<const std::byte> blob) noexcept {
    const std::span<const std::byte> read = blob.first(
        std::min(blob.size(), std::tuple_size_v<NamedCfgRecord> - 1)
    );
    if (read.empty())
        return {};
    const std::string_view field = infra::as_text(read.subspan(1));
    return field.substr(0, field.find('\0'));
}

ScalerCfgBlob encode_scaler_cfg(const ScalerSlots<ScalerSlot>& slots) noexcept {
    ScalerCfgBlob blob{};
    constexpr std::size_t kStride = std::tuple_size_v<NamedCfgRecord>;
    for (const ScalerSlotIndex slot : kScalerSlotOrder) {
        write_named_record(
            std::span(blob).subspan(slot.offset(kStride), kStride),
            slots[slot].mode.byte(),
            slots[slot].name.view()
        );
    }
    return blob;
}

BuiltFilterSet build_filter_set(const Vfs& vfs, const ScalerSlots<ScalerSlot>& slots) {
    BuiltFilterSet out;
    out.set = std::make_unique<FilterSet>();
    for (const ScalerSlotIndex slot : kScalerSlotOrder) {

        std::string path{svc::kVideoFilterDir};
        path.push_back('/');
        path += slots[slot].name.view();
        if (path.size() > kScalerNameCap)
            path.resize(kScalerNameCap);
        const auto bytes = read_file(vfs, path);
        const std::string_view text = bytes.empty() ? std::string_view{}
                                                    : infra::as_text(std::span(bytes));
        const FilterParse parsed = parse_video_filter(text);
        out.set->slots[slot].bank = parsed.bank;
        out.set->slots[slot].mode = slots[slot].mode;
        out.parsed[slot] = parsed.parsed();
    }
    return out;
}

std::unique_ptr<FilterSet> load_filter_set(
    const Vfs& vfs,
    CoreSlug core,
    const ScalerSeeds& seeds
) {
    std::string cfg_path = svc::card_rel({svc::kConfigDir, core.view()});
    cfg_path += "_scaler.cfg";
    const auto blob = read_file(vfs, cfg_path);
    const auto slots = decode_scaler_cfg(std::span<const std::byte>(blob), seeds);

    BuiltFilterSet built = build_filter_set(vfs, slots);
    for (const ScalerSlotIndex slot : kScalerSlotOrder) {
        if (!built.parsed[slot])
            built.set->slots[slot].mode = ScalerSlotMode::off();
    }
    return std::move(built.set);
}

namespace {

struct StoredPhases {
    std::span<const FilterPhase> phases;

    [[nodiscard]] constexpr const std::array<std::int16_t, kFilterTaps>& taps(
        FilterPhaseIndex phase
    ) const noexcept {
        return phase.taps(phases);
    }
};

}

std::uint16_t filter_bank_word(
    std::span<const FilterPhase> phases,
    FilterFormat fmt,
    FilterWireBank bank,
    FilterBankWordIndex i
) noexcept {
    return detail::filter_word(fmt, StoredPhases{phases}, base_index(bank), i);
}

FilterSendPlan plan_filter_banks(
    const FilterBank& horiz,
    const FilterBank& vert,
    FilterFormat fmt,
    bool send_horiz,
    bool send_vert
) noexcept {
    FilterSendPlan p{};
    if (fmt.encoding == FilterEncoding::None)
        return p;
    if (send_horiz)
        p.segs[p.count++] = {FilterWireBank::Horiz};
    if (send_vert)
        p.segs[p.count++] = {FilterWireBank::Vert};
    if (fmt.encoding == FilterEncoding::WordsAdaptive) {

        if (horiz.is_adaptive && send_horiz) {
            p.segs[p.count++] = {FilterWireBank::AdaptiveHoriz};
        } else if (vert.is_adaptive && send_vert) {
            p.segs[p.count++] = {FilterWireBank::AdaptiveVert};
        }
    }
    return p;
}

}
