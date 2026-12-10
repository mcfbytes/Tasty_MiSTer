// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "ui/browse_source.h"
#include "ui/browser_session.h"
#include "ui/page.h"
#include "svc/core_names.h"
#include "svc/types.h"

namespace mister::ui {

char browser_ascii_key(proto::KeyCode code) noexcept;

struct EntryLook {
    bool hide_datecode = false;
    infra::OptRef<const svc::CoreNames> names{};
};

[[nodiscard]] std::string display_name(
    const BrowserEntry& e,
    bool cores,
    const EntryLook& look = {}
);

[[nodiscard]] std::string hd_entry_label(
    const BrowserEntry& e,
    bool cores,
    const EntryLook& look = {}
);

class BrowserPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    BrowserPage(
        const IBrowseSource& src,
        BrowserSession::Request req,
        RowCount height,
        infra::OptRef<const os::IClock> clock
    ) noexcept
        : src_(src),
          req_(static_cast<BrowserSession::Request&&>(req)),
          height_(height),
          clock_(clock) {}

    PageId id() const override {
        TASTY_SEAT_BODY(BrowserPage);
        return PageId::Browser;
    }

    void on_enter(PageContext& ctx) override;

    Transition on_tick(PageContext& ctx) override;

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

    MenuMask mask() const override {
        TASTY_SEAT_BODY(BrowserPage);
        return MenuMask{};
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(BrowserPage);
        return session_.view().viewport().selected;
    }

    void set_selection(RowIndex i) override {
        TASTY_SEAT_BODY(BrowserPage);
        session_.view().select(i);
    }

    PageFacts facts() const override {
        TASTY_SEAT_BODY(BrowserPage);
        PageFacts f{};
        f.osd_rows = height_;

        f.allows_cfg_switch = req_.scan.cores_only;

        f.repeat_all_keys = true;
        f.front_page = true;
        return f;
    }

    bool back_is_idle() const override;

    BrowserSession& session() noexcept { return session_; }

    const BrowserSession& session() const noexcept { return session_; }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(BrowserPage);
        return refusals_.sum(session_.refusals());
    }

private:
    void follow_menu_(const PageContext& ctx) noexcept;

    void load_names_(const PageContext& ctx);
    EntryLook look_() const noexcept;

    bool has_pickable_() const noexcept;
    Transition select_current();

    bool navigate_(const UiEvent& ev);

    Transition handle_recents(const UiEvent& ev);

    Transition open_recents_list();

    os::RawMonotonicClock::time_point now() const noexcept {
        return clock_ ? clock_->now() : os::RawMonotonicClock::time_point{};
    }

    BrowserSession session_{};
    const IBrowseSource& src_;
    BrowserSession::Request req_{};
    RowCount height_{kFullOsdRows};
    infra::OptRef<const os::IClock> clock_;

    infra::OptRef<app::recents::RecentsStore> recents_{};
    infra::Tally refusals_{};
    bool hide_datecode_ = false;
    std::optional<svc::CoreNames> names_{};
};

}
