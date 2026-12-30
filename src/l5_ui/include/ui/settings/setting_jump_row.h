// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "svc/config/setting_id.h"
#include "ui/row.h"
#include "ui/settings/setting_layout.h"
#include "ui/types.h"

namespace mister::ui {

class SettingJumpRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Shows : std::uint8_t { Value, Path };

    explicit SettingJumpRow(svc::SettingId id, Shows shows = Shows::Value);

    explicit SettingJumpRow(StatusSetting status);

    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;

private:
    using PathText = decltype(app::hd::PageDescription::Row::value);

    svc::SettingId id_;
    svc::SettingId target_;
    Shows shows_;
    PathText path_{};
    StatusSetting status_ = StatusSetting::kCount;
};

}
