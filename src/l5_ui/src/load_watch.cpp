// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/load_watch.h"

#include <string>

#include "app/recents/recent_games.h"
#include "app/xml_kind.h"
#include "infra/path_parts.h"
#include "ui/game_title.h"

namespace mister::ui {
namespace {

[[nodiscard]] std::string_view core_label(std::string_view path) noexcept {
    const std::string_view stem = infra::stem(path);
    constexpr std::string_view kStamp = "_20";
    constexpr std::size_t kStampDigits = 6;
    const std::size_t at = stem.rfind(kStamp);
    const bool stamped = at != std::string_view::npos
        && at > 0
        && stem.size() - at - kStamp.size() >= kStampDigits;
    return stamped ? stem.substr(0, at) : stem;
}

}

void LoadWatch::name_(const Asked& asked, std::string_view loaded) noexcept {
    title_.clear();
    system_.clear();
    if (asked.core) {
        const std::string_view path = asked.core->path.view();
        switch (app::xml_kind_of(path)) {
            case app::XmlKind::Mra:
                (void)title_.assign(infra::stem(path));
                (void)system_.assign(app::recents::kManifestCore);
                break;
            case app::XmlKind::Mgl:
                (void)title_.assign(infra::stem(path));
                break;
            case app::XmlKind::Rbf:
                (void)title_.assign(core_label(path));
                break;
        }
    }
    if (asked.game) {
        if (!asked.core) {
            (void)system_.assign(loaded);
        } else if (system_.empty()) {
            system_ = title_;
        }
        const std::string title = game_title(asked.game->path.view());
        (void)title_.assign(title);
    }
}

void LoadWatch::forecast_(const Inputs& in) noexcept {
    if (in.forecast.heard == forecasts_seen_)
        return;
    forecasts_seen_ = in.forecast.heard;
    const auto band = in.forecast.estimate.band();

    after_answer_ = band;
    const bool ours = from_ && !in.forecast.tag.minted_before(from_);
    if (ours && clock_.active() && !clock_.holding())
        clock_.forecast(in.now, band);
}

void LoadWatch::round(const Inputs& in) noexcept {
    TASTY_SEAT_BODY(LoadWatch);
    const auto start = in.warm ? LoadClock::Start::Warm : LoadClock::Start::Cold;
    if (in.asks && !(in.asks->begun() == begun_seen_)) {
        begun_seen_ = in.asks->begun();

        if (!clock_.active() || clock_.holding())
            from_ = last_seen_.next();
        last_seen_ = in.asks->last_begun().tag;
        clock_.begin(in.now, start);
    }
    Asked asked{};
    if (in.asks && from_) {
        asked.core = in.asks->newest_pending_core(from_);
        asked.game = in.asks->newest_pending_game(from_);
    }
    const bool pending = asked.any();
    if (pending)
        name_(asked, in.core);
    forecast_(in);

    if (asked_ && !pending) {
        clock_.finish(in.now);
        answered_at_ = in.now;
    }
    asked_ = pending && clock_.active();
    if (!(in.heard == heard_seen_)) {
        heard_seen_ = in.heard;
        if (in.progress.dismisses()) {

            if (asked_) {
                clock_.transfer_done(in.now);
            } else {
                clock_.finish(in.now);
            }
        } else {
            if (!clock_.active() || clock_.holding()) {

                const bool follows_ask = answered_at_
                    && in.now - *answered_at_ <= LoadClock::kShowDelay;
                if (!pending && !follows_ask) {
                    system_.clear();
                    (void)title_.assign(in.core);
                }
                clock_.begin(in.now, start);
                if (follows_ask && after_answer_)
                    clock_.forecast(in.now, *after_answer_);
            }

            constexpr std::uint32_t kPercent = 100;
            clock_.sample(in.now, app::Percent::of(in.progress.scaled(kPercent)));
        }
    }
    clock_.tick(in.now);
}

void LoadWatch::describe(app::hd::PageDescription& out) const noexcept {
    TASTY_SEAT_BODY(LoadWatch);
    out = {};
    out.shape = app::hd::PageDescription::Shape::Loading;
    out.title = title_;
    out.crumb = system_;
    out.gauge = clock_.gauge();
}

}
