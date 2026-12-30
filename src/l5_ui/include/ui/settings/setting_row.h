// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "svc/config/setting_id.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::ui {

[[nodiscard]] constexpr RowKey setting_row_key(svc::SettingId id) noexcept {
    return RowKey::in_space(RowKeySpace::Setting, RowKey::Ordinal::of_enum(id));
}

[[nodiscard]] std::optional<svc::SettingId> setting_of_row_key(RowKey key) noexcept;

class SettingRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit SettingRow(svc::SettingId id) noexcept : id_(id) {}

    [[nodiscard]] svc::SettingId id() const noexcept { return id_; }

    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;
    Transition step(CycleDir dir, const RowCx& cx) override;

private:
    svc::SettingId id_;
};

}
