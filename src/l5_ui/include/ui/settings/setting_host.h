// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/hd/icon_id.h"
#include "app/hd/row_marks.h"
#include "infra/fixed_str.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "ui/transition.h"
#include "ui/types.h"

namespace mister::ui {

struct PageCall;
struct PageView;

class ISettingHost {
public:
    struct Shown {
        infra::FixedStr<24, infra::StrFit::Clip> value{};
        app::hd::IconId value_icon = app::hd::IconId::None;
        app::hd::RowMarks marks{};
        bool enabled = true;
        bool steps = false;
        bool on = false;
        infra::FixedStr<81, infra::StrFit::Clip> why{};
    };

    virtual ~ISettingHost() = default;

    [[nodiscard]] virtual Shown shown(svc::SettingId id, const PageView& at) const = 0;

    virtual void step(svc::SettingId id, CycleDir dir, PageCall& at) = 0;

    virtual Transition open(svc::SettingId id, PageCall& at) = 0;

    virtual void refuse() = 0;

    virtual void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) = 0;
};

}
