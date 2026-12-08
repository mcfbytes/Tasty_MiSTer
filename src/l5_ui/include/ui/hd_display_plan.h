// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd_look.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "svc/types.h"

namespace mister::ui {

class OsdStylePreference;
struct HdPlanInputs;
struct PageContext;

class HdDisplayPlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdDisplayPlan(const HdPlanInputs& in);
    HdDisplayPlan(const HdDisplayPlan&) = delete;
    HdDisplayPlan& operator=(const HdDisplayPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] std::uint32_t commands_published() const noexcept;

    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    [[nodiscard]] bool video_proc_shown_() const noexcept;

    [[nodiscard]] app::HdLook effective_look_() const;

    void follow_settings_();

    class ClassicAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ClassicAction(HdDisplayPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdDisplayPlan& plan_;
    };

    PageContext& ctx_;
    OsdStylePreference& style_;
    SettingAccess access_;
    infra::Tally refusals_{};
    std::uint32_t published_ = 0;
    ClassicAction classic_{*this};
    HdAskRow style_row_;

    bool video_proc_ = false;
    HdPushRow video_proc_row_{
        HdPushRow::Spec{.label = "Video processing", .page = PageId::VideoProc}
    };
    HdGatedRow video_proc_gate_{video_proc_row_, video_proc_};

    ISettingHost& host_{*this};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
