// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "app/input/capture_hit.h"
#include "app/types.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/define_session.h"
#include "ui/page.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::app::input {
struct JoyMapEnds;
}

namespace mister::os {
class IClock;
}

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

class ControllerPort;
class SettingsPort;

class HdDefineWizardPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        infra::OptRef<ControllerPort> port{};
        infra::OptRef<app::recents::UiWriteLane> writes{};
        infra::OptRef<SettingsPort> settings{};
        DefineSession::Pass first = DefineSession::Pass::System;
        std::optional<svc::KeyHash> only{};
        std::string core;
        std::string j_names;
    };

    explicit HdDefineWizardPage(Spec spec);

    ~HdDefineWizardPage() override;
    HdDefineWizardPage(const HdDefineWizardPage&) = delete;
    HdDefineWizardPage& operator=(const HdDefineWizardPage&) = delete;

    PageId id() const override;
    void on_enter(PageContext& ctx) override;
    bool walk(PageWalk& out) const override;
    bool describe(app::hd::PageDescription& out) const override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;
    PageFacts facts() const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] const std::optional<DefineSession>& session() const noexcept { return session_; }

    [[nodiscard]] std::optional<app::CaptureToken> pick_token() const noexcept {
        return pick_token_;
    }

    [[nodiscard]] bool saved() const noexcept { return saved_; }

private:
    [[nodiscard]] std::string_view scope_core_() const noexcept;

    Transition apply_(DefineSession::Act act);
    void arm_pick_();
    [[nodiscard]] bool arm_stream_();
    void disarm_();

    [[nodiscard]] bool store_();
    Transition leave_(bool save);
    [[nodiscard]] bool persist_swap_(DefineSession::Confirm confirm);

    Spec spec_;
    std::optional<DefineSession> session_{};
    std::optional<app::CaptureToken> token_{};
    std::optional<app::CaptureToken> pick_token_{};
    infra::OptRef<const app::input::JoyMapEnds> ends_{};
    infra::OptRef<const svc::Vfs> files_{};
    infra::OptRef<const os::IClock> clock_{};
    app::input::CaptureHitCell::Reader hit_reader_{};

    std::string device_;

    bool seen_gone_ = false;
    bool done_ = false;
    bool saved_ = false;
    infra::Tally refusals_{};
};

}
