// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "ui/browse_source.h"
#include "ui/browser_session.h"
#include "ui/scroll_line.h"
#include "ui/osd_tree.h"
#include "ui/page.h"
#include "ui/page_launches.h"
#include "ui/recents_clear.h"
#include "svc/core_names.h"
#include "svc/types.h"

namespace mister::ui {

struct MenuKnobs;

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

        const bool scan = !session_.recents_active();
        f.allows_cfg_switch = scan && front_end_ && req_.scan.cores_only;

        f.repeat_all_keys = tree_ == OsdTree::Hd || scan;
        f.front_page = scan;

        f.wake_every_round = clear_.wants_round()
            || (tree_ == OsdTree::Classic && scroll_line_().has_value());
        return f;
    }

    bool back_is_idle() const override;

    BrowserSession& session() noexcept { return session_; }

    const BrowserSession& session() const noexcept { return session_; }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(BrowserPage);
        return refusals_.sum(session_.refusals()).sum(clear_.refusals());
    }

private:
    void follow_menu_(const PageContext& ctx) noexcept;

    void load_names_(const PageContext& ctx);
    EntryLook look_() const noexcept;

    bool has_pickable_() const noexcept;

    BrowserEntry picked_(const BrowserEntry& e) const;
    Transition select_current();

    bool navigate_(const UiEvent& ev);
    enum class PageDir : std::uint8_t { Forward, Back };

    void page_(PageDir dir);
    Transition on_key_(const UiEvent& ev);

    void reprint_(const UiEvent& ev) noexcept;

    [[nodiscard]] std::string_view second_line_() const;

    void make_room_();

    Transition handle_recents(const UiEvent& ev);

    Transition leave_recents_();

    void walk_clearing_(PageWalk& out) const;
    [[nodiscard]] std::string_view recents_title_() const noexcept;

    Transition open_recents_list();

    [[nodiscard]] std::optional<ScrollLine> scroll_line_() const;

    os::RawMonotonicClock::time_point now() const noexcept {
        return clock_ ? clock_->now() : os::RawMonotonicClock::time_point{};
    }

    BrowserSession session_{};
    const IBrowseSource& src_;
    BrowserSession::Request req_{};
    RowCount height_{kFullOsdRows};
    infra::OptRef<const os::IClock> clock_;

    infra::OptRef<app::recents::RecentsStore> recents_{};
    infra::OptRef<const PageLaunches> launches_{};
    RecentsClear clear_{};
    infra::Tally refusals_{};
    OsdTree tree_ = OsdTree::Classic;
    os::RawMonotonicClock::time_point redrawn_{};
    bool browse_expand_ = false;
    bool key_held_ = false;
    bool front_end_ = false;
    bool hide_datecode_ = false;

    infra::OptRef<const MenuKnobs> knobs_{};
    std::optional<svc::CoreNames> names_{};
};

}
