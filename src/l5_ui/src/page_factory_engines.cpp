// SPDX-License-Identifier: GPL-3.0-or-later
#include <memory>
#include <utility>

#include "ui/hd_advanced_capture_page.h"
#include "ui/hd_advanced_plans.h"
#include "ui/hd_gun_cal_page.h"
#include "ui/hd_kbd_remap_page.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/page_factory.h"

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
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.controllers)
        return nullptr;
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!device.is_bound()) {
        return self.make_hd_list_(
            std::make_unique<HdEnginePickPlan>(self.plan_inputs_(ctx, arg), kKbdPick),
            arg
        );
    }
    return std::make_unique<HdKbdRemapPage>(HdKbdRemapPage::Spec{
        .port = ctx.controllers,
        .writes = ctx.writes,
        .files = infra::OptRef<const svc::Vfs>{ctx.files},
        .device = device
    });
}

std::unique_ptr<Page> PageFactory::build_gun_cal_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.controllers)
        return nullptr;
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!device.is_bound()) {
        return self.make_hd_list_(
            std::make_unique<HdEnginePickPlan>(self.plan_inputs_(ctx, arg), kGunPick),
            arg
        );
    }
    return std::make_unique<HdGunCalPage>(HdGunCalPage::Spec{
        .port = ctx.controllers,
        .writes = ctx.writes,
        .device = device,
        .core = engine_core_of(ctx).core
    });
}

std::unique_ptr<Page> PageFactory::build_advanced_list_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.controllers)
        return nullptr;
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!device.is_bound()) {
        return self.make_hd_list_(
            std::make_unique<HdEnginePickPlan>(self.plan_inputs_(ctx, arg), kRulesPick),
            arg
        );
    }
    return self.make_hd_list_(
        std::make_unique<HdAdvancedListPlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_advanced_edit_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.controllers || !arg.rule())
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<HdAdvancedEditPlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_advanced_buttons_(
    PageFactory& self,
    const PageArg& arg,
    PageContext& ctx
) {
    if (!ctx.controllers || !arg.rule())
        return nullptr;
    return self.make_hd_list_(
        std::make_unique<HdAdvancedButtonsPlan>(self.plan_inputs_(ctx, arg)),
        arg
    );
}

std::unique_ptr<Page> PageFactory::build_advanced_capture_(
    PageFactory&,
    const PageArg& arg,
    PageContext& ctx
) {
    const std::optional<PageArg::Rule> rule = arg.rule();
    if (!ctx.controllers || !rule)
        return nullptr;
    return std::make_unique<HdAdvancedCapturePage>(HdAdvancedCapturePage::Spec{
        .port = ctx.controllers,
        .writes = ctx.writes,
        .files = infra::OptRef<const svc::Vfs>{ctx.files},
        .device = rule->device,
        .slot = rule->slot,
        .core = engine_core_of(ctx).core
    });
}

}
