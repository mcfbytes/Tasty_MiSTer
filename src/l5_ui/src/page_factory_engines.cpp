// SPDX-License-Identifier: GPL-3.0-or-later
#include <memory>
#include <utility>

#include "ui/button_remap_page.h"
#include "ui/engine_core.h"
#include "ui/gun_cal_page.h"
#include "ui/hd_advanced_capture_page.h"
#include "ui/hd_advanced_plans.h"
#include "ui/hd_gun_cal_page.h"
#include "ui/hd_kbd_remap_page.h"
#include "ui/hd_plan_inputs.h"
#include "ui/kbd_remap_page.h"
#include "ui/page_arg.h"
#include "ui/page.h"
#include "ui/page_call.h"
#include "ui/page_context.h"
#include "ui/page_factory.h"
#include "ui/rule_edit_page.h"
#include "ui/rule_list_page.h"

namespace mister::ui {

namespace {

constexpr HdEnginePickPlan::Spec kKbdPick{
    .target = PageId::KbdMap,
    .pick = EnginePick::Keyboards,
    .title = "Remap keyboard",
    .none = "No keyboard connected"
};
constexpr HdEnginePickPlan::Spec kGunPick{
    .target = PageId::LightGunCal,
    .pick = EnginePick::LightGuns,
    .title = "Light gun calibration",
    .none = "No light gun connected"
};
constexpr HdEnginePickPlan::Spec kRulesPick{
    .target = PageId::AdvancedMapList,
    .pick = EnginePick::Any,
    .title = "Advanced rules",
    .none = "No controllers"
};

}

std::unique_ptr<Page> PageFactory::build_kbd_remap_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.controllers)
        return nullptr;

    if (parts.tree != OsdTree::Hd) {
        return std::make_unique<KbdRemapPage>();
    }
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!device.is_bound()) {
        return make_hd_list_(std::make_unique<HdEnginePickPlan>(kKbdPick), arg, at);
    }
    return std::make_unique<HdKbdRemapPage>(HdKbdRemapPage::Spec{.device = device});
}

std::unique_ptr<Page> PageFactory::build_button_remap_(
    const PageArg&,
    PageCall& at,
    const Parts&
) const {
    if (!at.ctx.controllers)
        return nullptr;
    return std::make_unique<ButtonRemapPage>(
        ButtonRemapPage::Spec{.core = engine_core_of(at.ctx).core}
    );
}

std::unique_ptr<Page> PageFactory::build_gun_cal_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.controllers)
        return nullptr;

    if (parts.tree != OsdTree::Hd) {
        return std::make_unique<GunCalPage>(GunCalPage::Spec{
            .core = engine_core_of(at.ctx).core,
            .opener = parts.focused ? parts.focused->mask(at.view()) : MenuMask{}
        });
    }
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!device.is_bound()) {
        return make_hd_list_(std::make_unique<HdEnginePickPlan>(kGunPick), arg, at);
    }
    return std::make_unique<HdGunCalPage>(
        HdGunCalPage::Spec{.device = device, .core = engine_core_of(at.ctx).core}
    );
}

std::unique_ptr<Page> PageFactory::build_advanced_list_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.controllers)
        return nullptr;
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (parts.tree != OsdTree::Hd) {

        if (!device.is_bound())
            return nullptr;
        EngineCore core = engine_core_of(at.ctx);
        return std::make_unique<RuleListPage>(
            RuleListPage::Spec{
                .device = device,
                .core = std::move(core.core),
                .j_names = std::move(core.j_names)
            },
            at
        );
    }
    if (!device.is_bound()) {
        return make_hd_list_(std::make_unique<HdEnginePickPlan>(kRulesPick), arg, at);
    }
    return make_hd_list_(
        std::make_unique<HdAdvancedListPlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_advanced_edit_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.controllers || !arg.rule())
        return nullptr;
    if (parts.tree != OsdTree::Hd) {
        EngineCore core = engine_core_of(at.ctx);
        return std::make_unique<RuleEditPage>(
            RuleEditPage::Spec{
                .device = arg.rule()->device,
                .slot = arg.rule()->slot,
                .core = std::move(core.core),
                .j_names = std::move(core.j_names)
            },
            at
        );
    }
    return make_hd_list_(
        std::make_unique<HdAdvancedEditPlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_advanced_buttons_(
    const PageArg& arg,
    PageCall& at,
    const Parts& parts
) const {
    if (!at.ctx.controllers || !arg.rule())
        return nullptr;
    return make_hd_list_(
        std::make_unique<HdAdvancedButtonsPlan>(plan_inputs_(arg, at, parts)),
        arg,
        at
    );
}

std::unique_ptr<Page> PageFactory::build_advanced_capture_(
    const PageArg& arg,
    PageCall& at,
    const Parts&
) const {
    const std::optional<PageArg::Rule> rule = arg.rule();
    if (!at.ctx.controllers || !rule)
        return nullptr;
    return std::make_unique<HdAdvancedCapturePage>(HdAdvancedCapturePage::Spec{
        .device = rule->device,
        .slot = rule->slot,
        .core = engine_core_of(at.ctx).core
    });
}

}
