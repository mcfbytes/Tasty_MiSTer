// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "svc/config/setting_id.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::ui {

class SettingJumpRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit SettingJumpRow(svc::SettingId id) noexcept;

    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowCx& cx) const override;
    Transition select(const RowCx& cx) override;

private:
    svc::SettingId id_;
    svc::SettingId target_;
};

}
