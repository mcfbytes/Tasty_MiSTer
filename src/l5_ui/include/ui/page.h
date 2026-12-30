// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "app/info_plane.h"
#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "cores/progress.h"
#include "proto/info_window.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/connect_demand.h"
#include "ui/page_call.h"
#include "ui/page_facts.h"
#include "ui/page_id.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/popup_answer.h"
#include "ui/transition.h"
#include "ui/types.h"

namespace mister::proto {
class ItemTable;
}

namespace mister::app::hd {
struct PageDescription;
enum class RowTier : std::uint8_t;
}

namespace mister::ui {

struct UiEvent;

class OsdRenderer;
struct BuildEnv;
struct PageWalk;
class ICorePage;

class IProgressView {
public:
    virtual ~IProgressView() = default;
    virtual void set_progress(cores::Progress progress) noexcept = 0;

protected:
    IProgressView() = default;
    IProgressView(const IProgressView&) = default;
    IProgressView& operator=(const IProgressView&) = default;
};

class IMaskRebuild {
public:
    virtual ~IMaskRebuild() = default;
    virtual void rebuild(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) = 0;
    virtual proto::SubmenuNo page() const noexcept = 0;

protected:
    IMaskRebuild() = default;
    IMaskRebuild(const IMaskRebuild&) = default;
    IMaskRebuild& operator=(const IMaskRebuild&) = default;
};

enum class UserHold : std::uint8_t { Began, Ended };

inline constexpr std::string_view kUserHoldResetText = "       Reset to default";

class Page {
public:
    TASTY_SEAT_RESIDENT(Ui);

    virtual ~Page() = default;

    virtual PageId id() const = 0;

    virtual void on_enter(PageCall&) {}

    virtual void on_exit(PageCall&) noexcept {}

    virtual bool walk(PageWalk& out, const PageView& at) const = 0;

    virtual void render(OsdRenderer& out, const PageView& at) const {
        TASTY_SEAT_BODY(Page);
        app::hd::PageDescription page{};
        PageWalk w{page};
        if (!walk(w, at))
            return;
        draw_classic(out, w);
    }

    template <class Walker>
    [[nodiscard]] static bool describe_walk(
        const Walker& source,
        app::hd::PageDescription& out,
        const PageView& at
    ) {
        TASTY_SEAT_BODY(Page);
        app::hd::PageDescription page{};
        page.first = out.first;
        PageWalk w{page};
        if (!source.walk(w, at))
            return false;
        (void)w.copy_hd_rows();
        out = page;
        return true;
    }

    virtual bool describe(app::hd::PageDescription& out, const PageView& at) const {
        TASTY_SEAT_BODY(Page);
        return describe_walk(*this, out, at);
    }

    virtual bool describe_hub(app::hd::PageDescription&, const PageView&) const {
        TASTY_SEAT_BODY(Page);
        return false;
    }

    virtual Transition handle(const UiEvent&, PageCall& at) = 0;

    [[nodiscard]] virtual std::optional<PopupAnswer> take_answer() { return std::nullopt; }

    [[nodiscard]] virtual std::optional<Transition> on_answer(const PopupAnswer&, PageCall&) {
        TASTY_SEAT_BODY(Page);
        return std::nullopt;
    }

    virtual void on_answered(const Transition&) {}

    virtual bool take_user_hold(UserHold, PageCall&) { return false; }

    virtual void on_facts(PageCall&) {}

    [[nodiscard]] virtual std::optional<proto::InfoWindow> info_window(const PageView&) const {
        return {};
    }

    [[nodiscard]] virtual app::InfoAnchor info_anchor(const PageView&) const {
        return app::InfoAnchor::InfoOrigin;
    }

    virtual infra::OptRef<IProgressView> progress_view() { return {}; }

    virtual infra::OptRef<IMaskRebuild> mask_rebuild() { return {}; }

    virtual infra::OptRef<ICorePage> core_page() {
        TASTY_SEAT_BODY(Page);
        return {};
    }

    virtual bool holds_live_script() const { return false; }

    virtual Transition on_tick(PageCall&) { return Transition{}; }

    virtual Transition open_root_child(PageCall&) { return Transition{}; }

    virtual MenuMask mask(const PageView&) const { return MenuMask{}; }

    virtual void set_selection(RowIndex, PageCall&) {}

    virtual RowIndex selection() const { return RowIndex{}; }

    struct TierRun {
        app::hd::RowTier tier;
        MenuMask rows;
    };

    virtual std::optional<TierRun> tier_run(RowIndex row, const PageView&) const {
        (void)row;
        return std::nullopt;
    }

    virtual PageFacts facts() const { return kDefaultPageFacts; }

    RowCount osd_height() const noexcept { return facts().osd_rows; }

    virtual bool bt_pairing_active() const { return false; }

    virtual bool runs_a_process() const { return false; }

    virtual ConnectDemand connect_demand() const { return ConnectDemand{}; }

    virtual app::StatusDemand status_demand() const { return app::StatusDemand{}; }

    virtual bool back_is_idle(const PageView&) const { return false; }

    virtual infra::Tally refusals() const noexcept { return infra::Tally{}; }

protected:
    Page() = default;
    Page(const Page&) = default;
    Page& operator=(const Page&) = default;

    void draw_classic(OsdRenderer& out, const PageWalk& w) const;
};

}
