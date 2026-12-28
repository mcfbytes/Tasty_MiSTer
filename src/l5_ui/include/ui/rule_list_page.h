// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "app/input/roster_entry.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/input/advanced_map.h"
#include "svc/input/device_index_maps.h"
#include "svc/types.h"
#include "app/map_sources.h"
#include "ui/page.h"
#include "ui/rule_texts.h"
#include "ui/types.h"

namespace mister::ui {

class ControllerPort;

class RuleListPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        infra::OptRef<const ControllerPort> port{};
        app::MapSources maps{};
        svc::KeyHash device{};
        std::string core;
        std::string j_names;
    };

    static constexpr RowIndex kNewRow{};

    explicit RuleListPage(Spec spec);

    PageId id() const override;
    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;
    void on_facts(const SystemFacts& sys, const SessionFacts& session) override;
    PageFacts facts() const override;
    MenuMask mask() const override;
    void set_selection(RowIndex at) override;
    RowIndex selection() const override;
    infra::Tally refusals() const noexcept override;

private:
    void reload_();

    [[nodiscard]] bool full_() const noexcept;
    [[nodiscard]] RowCount lines_() const noexcept;
    [[nodiscard]] std::string text_at_(RowIndex line) const;

    Spec spec_;
    CoreButtonNames buttons_;
    svc::input::DeviceIndexMaps numbering_{};
    std::vector<svc::input::AdvancedRule> rules_{};
    std::optional<svc::AdvancedSlot> free_{};
    RowIndex sel_{};
    RowIndex first_line_{};
    bool stale_ = false;
    bool redraw_ = false;
    infra::Tally refusals_{};
};

}
