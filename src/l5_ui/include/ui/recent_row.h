// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/page_description.h"
#include "app/recents/recent_games.h"
#include "infra/seat.h"
#include "ui/ask_id.h"
#include "ui/hd_rows/state_row.h"
#include "ui/popup_answer.h"
#include "ui/recent_launch.h"

namespace mister::ui {

[[nodiscard]] std::string recent_row_title(const app::recents::RecentGames::Record& record);
[[nodiscard]] RowKey recent_row_key(const app::recents::RecentGames::Record& record) noexcept;

template <class State>
class RecentRow final : public IStateRow<State> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit RecentRow(
        app::recents::RecentGames::Record record,
        app::hd::RowTier tier = app::hd::RowTier::Place
    )
        : record_(std::move(record)),
          tier_(tier),
          title_(recent_row_title(record_)) {
        TASTY_SEAT_BODY(RecentRow);
    }

    bool shown(const State&, const RowView&) const override {
        TASTY_SEAT_BODY(RecentRow);
        return !title_.empty();
    }

    std::optional<RowKey> key() const override {
        TASTY_SEAT_BODY(RecentRow);
        return recent_row_key(record_);
    }

    app::hd::PageDescription::Row describe(const State&, const RowView&) const override {
        TASTY_SEAT_BODY(RecentRow);
        app::hd::PageDescription::Row out{};
        out.kind = app::hd::PageDescription::RowKind::Action;
        out.tier = tier_;
        (void)out.label.assign(title_);
        (void)out.value.assign(record_.core);
        return out;
    }

    Transition select(State& s, const RowCx& cx) override {
        TASTY_SEAT_BODY(RecentRow);
        if (!s.launch_.asks_first(record_))
            return s.launch_.launch(record_, cx.at);
        asked_ = s.launch_.mint(cx.at);
        std::string from = "Switch to ";
        from.append(record_.core);
        std::string load = "and load ";
        load.append(title_);
        load.push_back('?');
        return s.launch_
            .ask(asked_, title_, std::vector<std::string>{std::move(from), std::move(load)}, cx.at);
    }

    std::optional<Transition> answer(State& s, const PopupAnswer& answer, PageCall& at) override {
        TASTY_SEAT_BODY(RecentRow);
        const auto confirmed = answer.answering<ConfirmAnswer>(asked_);
        if (!confirmed)
            return std::nullopt;

        if (!confirmed->choice
            || *confirmed->choice != RecentLaunch::row_of(RecentLaunch::YesNo::Yes))
            return Transition::pop();
        return s.launch_.launch(record_, at);
    }

    [[nodiscard]] const app::recents::RecentGames::Record& record() const noexcept {
        return record_;
    }

private:
    app::recents::RecentGames::Record record_;
    app::hd::RowTier tier_;
    std::string title_;
    AskId asked_{};
};

}
