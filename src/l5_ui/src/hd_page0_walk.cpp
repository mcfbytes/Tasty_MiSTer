// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_page0_walk.h"

#include <memory>
#include <optional>

#include "ui/option_host.h"
#include "ui/option_item.h"

namespace mister::ui {
namespace {

class PulseRecorder final : public IOptionHost {
public:
    void refuse() override {}

    proto::FieldValue field(proto::BitField) const override { return {}; }

    void write_status(proto::BitField, proto::FieldValue) override {}

    void toggle(proto::BitField bits, bool ex) override {
        edge = proto::ResetEdge::osd_toggle(bits.start, ex);
    }

    Transition open_browser(const OptionItem&) override { return Transition{}; }

    PageId core_page(CorePage) const override { return PageId::None; }

    std::optional<proto::ResetEdge> edge{};
};

}

BuildEnv HdPage0Walk::page0_of(const BuildEnv& env) noexcept {
    BuildEnv page0 = env;
    page0.page = proto::kRootSubmenu;
    page0.flat = false;
    return page0;
}

bool HdPage0Walk::run(
    const proto::ItemTable& table,
    const BuildEnv& env,
    bool attempt,
    const CoreVerbs& verbs,
    PlaceFacts facts
) {
    TASTY_SEAT_BODY(HdPage0Walk);
    const BuildEnv page0 = page0_of(env);
    placer_.reset();
    if (attempt) {
        model_.build(table, page0);
        placer_.emplace(model_, page0.slots, verbs, facts);
    }
    return placer_.has_value();
}

infra::OptRef<const OptionItem> HdPage0Walk::slot_row(proto::FileRowId want) const {
    TASTY_SEAT_BODY(HdPage0Walk);
    if (!placer_)
        return {};
    for (const OptionItem* it : placer_->slots()) {
        const std::optional<proto::FileRowId> row = it->file_row();
        if (row && *row == want)
            return infra::OptRef<const OptionItem>{*it};
    }
    return {};
}

infra::OptRef<const OptionItem> HdPage0Walk::placed(Placement want) const {
    TASTY_SEAT_BODY(HdPage0Walk);
    if (!placer_)
        return {};
    for (const std::unique_ptr<OptionItem>& it : model_.items()) {
        if (placer_->of(*it) == want)
            return infra::OptRef<const OptionItem>{*it};
    }
    return {};
}

infra::OptRef<const OptionItem> HdPage0Walk::option_on(proto::BitField field) const {
    TASTY_SEAT_BODY(HdPage0Walk);
    if (!placer_ || !field.valid())
        return {};
    for (const std::unique_ptr<OptionItem>& it : model_.items()) {
        if (it->cycle_field() == field) {
            return infra::OptRef<const OptionItem>{*it};
        }
    }
    return {};
}

std::optional<proto::ResetEdge> HdPage0Walk::pulse_of(const OptionItem& item) {
    TASTY_SEAT_BODY(HdPage0Walk);
    PulseRecorder recorder;
    (void)item.select(recorder);
    return recorder.edge;
}

std::optional<proto::ResetEdge> HdPage0Walk::trigger_edge(
    const std::optional<proto::BitField>& declared,
    Placement placed_as
) const {
    TASTY_SEAT_BODY(HdPage0Walk);
    if (!declared)
        return std::nullopt;
    if (const infra::OptRef<const OptionItem> row = placed(placed_as)) {
        if (const std::optional<proto::ResetEdge> edge = pulse_of(*row))
            return edge;
    }
    return proto::ResetEdge::osd_toggle(declared->start, false);
}

}
