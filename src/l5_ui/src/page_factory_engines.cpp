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
#include "ui/page_context.h"
#include "ui/page_factory.h"
#include "ui/page_stack.h"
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

app::MapSources map_sources(const PageContext& ctx) {
    return app::MapSources{.files = infra::OptRef<const svc::Vfs>{ctx.files}, .writes = ctx.writes};
}

}

std::unique_ptr<Page> PageFactory::build_kbd_remap_(const PageArg& arg, PageContext& ctx) {
    if (!ctx.controllers)
        return nullptr;

    if (!hd_tree()) {
        return std::make_unique<KbdRemapPage>(KbdRemapPage::Spec{
            .port = ctx.controllers,
            .maps = {.files = infra::OptRef<const svc::Vfs>{ctx.files}, .writes = ctx.writes}
        });
    }
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!device.is_bound()) {
        return make_hd_list_(
            std::make_unique<HdEnginePickPlan>(plan_inputs_(ctx, arg), kKbdPick),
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

std::unique_ptr<Page> PageFactory::build_button_remap_(const PageArg&, PageContext& ctx) {
    if (!ctx.controllers)
        return nullptr;
    return std::make_unique<ButtonRemapPage>(ButtonRemapPage::Spec{
        .port = ctx.controllers,
        .maps = map_sources(ctx),
        .core = engine_core_of(ctx).core
    });
}

std::unique_ptr<Page> PageFactory::build_gun_cal_(const PageArg& arg, PageContext& ctx) {
    if (!ctx.controllers)
        return nullptr;

    if (!hd_tree()) {
        const infra::OptRef<const Page> opener = w_.stack.focus_top();
        return std::make_unique<GunCalPage>(GunCalPage::Spec{
            .port = ctx.controllers,
            .writes = ctx.writes,
            .core = engine_core_of(ctx).core,
            .opener = opener ? opener->mask() : MenuMask{}
        });
    }
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!device.is_bound()) {
        return make_hd_list_(
            std::make_unique<HdEnginePickPlan>(plan_inputs_(ctx, arg), kGunPick),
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

std::unique_ptr<Page> PageFactory::build_advanced_list_(const PageArg& arg, PageContext& ctx) {
    if (!ctx.controllers)
        return nullptr;
    const svc::KeyHash device = arg.device().value_or(svc::KeyHash{});
    if (!hd_tree()) {

        if (!device.is_bound())
            return nullptr;
        EngineCore core = engine_core_of(ctx);
        return std::make_unique<RuleListPage>(RuleListPage::Spec{
            .port = infra::OptRef<const ControllerPort>{*ctx.controllers},
            .maps = map_sources(ctx),
            .device = device,
            .core = std::move(core.core),
            .j_names = std::move(core.j_names)
        });
    }
    if (!device.is_bound()) {
        return make_hd_list_(
            std::make_unique<HdEnginePickPlan>(plan_inputs_(ctx, arg), kRulesPick),
            arg
        );
    }
    return make_hd_list_(std::make_unique<HdAdvancedListPlan>(plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_advanced_edit_(const PageArg& arg, PageContext& ctx) {
    if (!ctx.controllers || !arg.rule())
        return nullptr;
    if (!hd_tree()) {
        EngineCore core = engine_core_of(ctx);
        return std::make_unique<RuleEditPage>(RuleEditPage::Spec{
            .port = ctx.controllers,
            .maps = map_sources(ctx),
            .rates = autofire_rates_of(ctx),
            .device = arg.rule()->device,
            .slot = arg.rule()->slot,
            .core = std::move(core.core),
            .j_names = std::move(core.j_names)
        });
    }
    return make_hd_list_(std::make_unique<HdAdvancedEditPlan>(plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_advanced_buttons_(const PageArg& arg, PageContext& ctx) {
    if (!ctx.controllers || !arg.rule())
        return nullptr;
    return make_hd_list_(std::make_unique<HdAdvancedButtonsPlan>(plan_inputs_(ctx, arg)), arg);
}

std::unique_ptr<Page> PageFactory::build_advanced_capture_(const PageArg& arg, PageContext& ctx) {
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
