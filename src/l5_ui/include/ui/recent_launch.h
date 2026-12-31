// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "app/recents/recent_games.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/ask_id.h"
#include "ui/confirm_body.h"
#include "ui/confirm_lines.h"
#include "ui/transition.h"
#include "ui/hd_page0_walk.h"
#include "ui/slot_pick_host.h"
#include "svc/types.h"

namespace mister::ui {

class OptionItem;
struct HdPlanInputs;
struct PageContext;

class RecentLaunch final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class YesNo : std::uint8_t { Yes, No };

    [[nodiscard]] static constexpr RowIndex row_of(YesNo answer) noexcept {
        switch (answer) {
            case YesNo::Yes:
                return RowIndex{0};
            case YesNo::No:
                return RowIndex{1};
        }
        return RowIndex{};
    }

    explicit RecentLaunch(const HdPlanInputs& in);
    RecentLaunch(const RecentLaunch&) = delete;
    RecentLaunch& operator=(const RecentLaunch&) = delete;

    [[nodiscard]] bool asks_first(const app::recents::RecentGames::Record& r) const;

    Transition launch(const app::recents::RecentGames::Record& r, PageCall& at);

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    [[nodiscard]] AskId mint(PageCall& at) noexcept;

    [[nodiscard]] Transition ask(AskId id, std::string_view title, ConfirmLines body, PageCall& at);

    [[nodiscard]] infra::Tally refusals() const noexcept;

private:
    [[nodiscard]] infra::OptRef<const OptionItem> slot_for_(
        const app::recents::RecentGames::Record& r
    ) const;
    app::recents::RecentGames::RunningImage running_image_;
    SlotPickHost::Env env_;
    HdPage0Walk page0_;
    std::optional<SlotPickHost> picks_;
    bool front_end_ = false;
    infra::Tally refusals_{};
};

}
