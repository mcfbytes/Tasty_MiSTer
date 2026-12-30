// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/placer.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>

#include "app/session_identity.h"
#include "proto/reset_edge.h"
#include "ui/option_host.h"
#include "ui/options_model.h"
#include "ui/option_item.h"

namespace mister::ui {
namespace {

using Kind = OptionItem::Kind;

struct KindPlace {
    Kind kind;
    Placement base;
    bool slot;
    bool pulse;
};

constexpr std::array<KindPlace, kKindRowCount> kKindPlaces{{
    {Kind::Page, Placement::CoreSettings, false, false},
    {Kind::File, Placement::CoreSettings, true, false},
    {Kind::Image, Placement::CoreSettings, true, false},
    {Kind::Cheats, Placement::Cheats, false, false},
    {Kind::Manual, Placement::CoreSettings, false, false},
    {Kind::Dip, Placement::CoreSettings, false, false},
    {Kind::Toggle, Placement::CoreSettings, false, true},
    {Kind::ToggleClose, Placement::CoreSettings, false, true},
    {Kind::Cycle, Placement::CoreSettings, false, false},
    {Kind::Separator, Placement::CoreSettings, false, false},
    {Kind::Addon, Placement::Hidden, false, false},
    {Kind::DefMra, Placement::Hidden, false, false},
    {Kind::JoyNames, Placement::Hidden, false, false},
    {Kind::Info, Placement::CoreAbout, false, false},
    {Kind::Version, Placement::CoreAbout, false, false},
    {Kind::CfgVer, Placement::CoreAbout, false, false},
    {Kind::NoOsd, Placement::Hidden, false, false},
    {Kind::Unknown, Placement::Hidden, false, false},
    {Kind::Exit, Placement::Hidden, false, false},
}};

consteval bool kind_places_are_indexed_by_kind() {
    for (std::size_t i = 0; i < kKindPlaces.size(); ++i) {
        if (static_cast<std::size_t>(kKindPlaces[i].kind) != i)
            return false;
    }
    return true;
}

static_assert(kind_places_are_indexed_by_kind());

class PulseRecorder final : public IOptionHost {
public:
    void refuse() override {}

    proto::FieldValue field(proto::BitField, const PageView&) const override { return {}; }

    void write_status(proto::BitField, proto::FieldValue, PageCall&) override {}

    void toggle(proto::BitField bits, bool ex, PageCall&) override {
        edge = proto::ResetEdge::osd_toggle(bits.start, ex);
    }

    Transition open_browser(const OptionItem&, PageCall&) override { return Transition{}; }

    PageId core_page(CorePage) const override { return PageId::None; }

    std::optional<proto::ResetEdge> edge{};
};

}

Placer::Placer(
    const OptionsModel& walk,
    std::span<const cores::FileSlot> slots,
    const CoreVerbs& verbs,
    PlaceFacts facts,
    PageCall& at
)
    : game_(walk, slots) {
    TASTY_SEAT_BODY(Placer);
    placed_.reserve(walk.items().size());
    bool reset_taken = false;
    for (const std::unique_ptr<OptionItem>& it : walk.items()) {
        Placement p = classify_(*it, verbs, facts, at);

        if (p == Placement::ResetGame) {
            if (reset_taken)
                p = Placement::CoreSettings;
            reset_taken = true;
        }
        placed_.push_back(Placed{.item = it.get(), .placement = p});
        if (p == Placement::Slot && it->selectable_index && !it->disabled)
            slots_.push_back(it.get());
    }
}

Placement Placer::of(const OptionItem& item) const {
    TASTY_SEAT_BODY(Placer);
    for (const Placed& p : placed_) {
        if (p.item == &item)
            return p.placement;
    }
    return Placement::Hidden;
}

std::optional<proto::ResetEdge> Placer::pulse_of(const OptionItem& item, PageCall& at) {
    TASTY_SEAT_BODY(Placer);
    PulseRecorder recorder;
    (void)item.select(recorder, at);
    return recorder.edge;
}

bool Placer::resets_the_game_(const OptionItem& it, PageCall& at) const {
    if (it.page != proto::kRootSubmenu || !it.drawn_row || !it.selectable_index || it.disabled)
        return false;
    const std::optional<proto::ResetEdge> edge = pulse_of(it, at);
    return edge && !edge->ex && edge->toggles_reset_bit();
}

Placement Placer::classify_(
    const OptionItem& it,
    const CoreVerbs& verbs,
    PlaceFacts facts,
    PageCall& at
) const {
    const KindPlace& row = kKindPlaces[static_cast<std::size_t>(it.kind)];
    if (row.slot) {
        return it.page == proto::kRootSubmenu && it.drawn_row ? Placement::Slot
                                                              : Placement::CoreSettings;
    }
    if (!row.pulse)
        return row.base;
    if (facts.savestate_declared && facts.savestate_live) {
        if (verbs.save && it.bits == *verbs.save)
            return Placement::SaveState;
        if (verbs.restore && it.bits == *verbs.restore)
            return Placement::LoadState;
    }
    return resets_the_game_(it, at) ? Placement::ResetGame : Placement::CoreSettings;
}

}
