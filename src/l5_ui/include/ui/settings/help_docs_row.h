// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/browser_host.h"
#include "ui/browser_session.h"
#include "ui/row.h"

namespace mister::app {
class IBrowseSource;
}

namespace mister::ui {

using IBrowseSource = app::IBrowseSource;

struct PageContext;

[[nodiscard]] std::string docs_home_of(const IBrowseSource& storage, std::string_view core);

[[nodiscard]] std::string docs_home_of(const PageContext& ctx);

[[nodiscard]] std::string docs_folder_of(const PageContext& ctx);

[[nodiscard]] BrowserSession::Request docs_browse(std::string home, IBrowserHost& host);

class HelpDocsRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Game {
        std::string_view core;
        std::string_view path;
    };

    HelpDocsRow(std::string_view label, PageContext& ctx);

    app::hd::PageDescription::Row describe(const RowCx& cx) const override;
    Transition select(const RowCx& cx) override;

    [[nodiscard]] std::string_view why_greyed() const noexcept;

private:
    class PickHost final : public IBrowserHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit PickHost(PageContext& ctx) noexcept : ctx_(ctx) {}

        Transition on_picked(const BrowserEntry& e, std::string_view path) override;
        Transition on_cancel() override;

    private:
        PageContext& ctx_;
    };

    PageContext& ctx_;
    decltype(app::hd::PageDescription::Row::label) label_{};
    std::string home_;
    PickHost host_;
};

[[nodiscard]] std::optional<std::string> game_manual_of(
    const IBrowseSource& storage,
    HelpDocsRow::Game game
);

}
