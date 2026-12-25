// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include <array>
#include <cstddef>

#include "app/ini_cell.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/page.h"
#include "ui/row.h"
#include "ui/settings/core_volume_row.h"
#include "ui/settings/volume_row.h"
#include "ui/sys_info_box.h"

namespace mister::app {
class UiRequestRing;
}

namespace mister::ui {

enum class MiscItem : std::uint8_t { Config, CoreVolume, GlobalVolume, Exit };

class MiscPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit MiscPage(const app::IniCell& ini) noexcept : ini_(ini) {}

    PageId id() const override {
        TASTY_SEAT_BODY(MiscPage);
        return PageId::Misc;
    }

    void on_enter(PageContext& ctx) override;

    Transition on_tick(PageContext& ctx) override;

    ConnectDemand connect_demand() const override {
        TASTY_SEAT_BODY(MiscPage);
        return ConnectDemand::net_page();
    }

    app::StatusDemand status_demand() const override {
        TASTY_SEAT_BODY(MiscPage);
        return app::StatusDemand::vitals_and_battery();
    }

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;
    PageFacts facts() const override;
    MenuMask mask() const override;

    void set_selection(RowIndex i) override;
    RowIndex selection() const override;

    [[nodiscard]] std::string row_text(proto::OsdRow row) const;
    [[nodiscard]] bool present(svc::IniChoice c) const noexcept;
    void cycle(bool forward);

    [[nodiscard]] svc::IniChoice choice() const noexcept {
        TASTY_SEAT_BODY(MiscPage);
        return choice_;
    }

private:
    struct Shown {
        std::array<MiscItem, infra::ordinal(MiscItem::Exit) + 1> items{};
        RowCount count{};

        [[nodiscard]] RowSpan<const MiscItem> view() const noexcept {
            return RowSpan<const MiscItem>{std::span<const MiscItem>{items.data(), count.size()}};
        }
    };

    [[nodiscard]] bool shows_(MiscItem item) const;
    [[nodiscard]] Shown shown_items_() const;
    [[nodiscard]] MiscItem selected_() const;
    [[nodiscard]] app::hd::PageDescription::Row hd_row_(MiscItem item) const;

    [[nodiscard]] infra::OptRef<IRow> volume_row_(MiscItem item);
    void switch_to_();

    const app::IniCell& ini_;
    infra::OptRef<app::UiRequestRing> asks_{};
    svc::IniChoice choice_ = svc::IniChoice::Main;
    MiscItem sel_ = MiscItem::Exit;
    SysInfoBox box_{};
    std::optional<CoreVolumeRow> core_volume_{};
    std::optional<VolumeRow> global_volume_{};
};

}
