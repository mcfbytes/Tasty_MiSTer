// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/api/api_topics.h"
#include "app/api/notice_writer.h"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/wired_end.h"

namespace mister::app::api {

ApiTopics::ApiTopics(Sources from) noexcept
    : from_(std::move(from)),
      lane_(infra::wired_end(from_.notices.consumer(), "ApiNoticeLane consumer minted twice")) {
    for (infra::Tally& rev : revs_)
        rev.set(infra::Tally{1});
}

ApiTopicSet ApiTopics::refresh() noexcept {
    ApiTopicSet changed{};
    if (session_reader_.take_if_changed(from_.session, session_))
        moved_(changed, ApiTopic::Core);
    if (const std::optional<SlotOccupancy> now = slots_reader_.take_if_changed(from_.slots);
        now && !(now->conf_gen == slots_.conf_gen && now->slots == slots_.slots)) {
        slots_ = *now;
        moved_(changed, ApiTopic::Media);
    }
    if (take_menu_())
        moved_(changed, ApiTopic::Menu);

    if (timing_reader_.take_if_changed(from_.timing, timing_)) {
        vsync_timeouts_ = infra::Tally{from_.stats.spin_timeouts.get()};
        moved_(changed, ApiTopic::Timing);
    }
    take_notices_();
    return changed;
}

void ApiTopics::moved_(ApiTopicSet& set, ApiTopic topic) noexcept {
    set.insert(topic);
    revs_[infra::ordinal(topic)].add();
}

bool ApiTopics::take_menu_() noexcept {
    const std::optional<UiPageRecord> now = menu_reader_.take_if_changed(from_.menu);
    if (!now)
        return false;
    const Menu menu{.page = now->kind, .keys = now->keys, .depth = now->depth};
    if (menu == menu_)
        return false;
    menu_ = menu;
    return true;
}

void ApiTopics::take_notices_() noexcept {
    while (const std::optional<ApiNotice> notice = lane_.pop())
        log_.add(*notice);
    const infra::Tally losses{from_.notices.losses().total()};
    log_.skip(losses.since(lane_losses_));
    lane_losses_ = losses;
}

void ApiTopics::write(infra::JsonLineOut& out, ApiTopic topic) const noexcept {
    if (topic == ApiTopic::Notice) {
        write_notice(out, NoticeLog::Next{.entry = log_.last()});
        return;
    }
    out.digits("rev", revs_[infra::ordinal(topic)].text());
    out.begin_object("state");
    switch (topic) {
        case ApiTopic::Core:
            write_core_(out);
            break;
        case ApiTopic::Media:
            write_media_(out);
            break;
        case ApiTopic::Menu:
            write_menu_(out);
            break;
        case ApiTopic::Timing:
            write_timing_(out);
            break;
        case ApiTopic::Notice:
        case ApiTopic::kCount:
            break;
    }
    out.end_object();
}

void ApiTopics::write_core_(infra::JsonLineOut& out) const noexcept {
    out.str("phase", name(session_.phase));
    out.digits("gen", session_.gen.text());
    out.str("name", session_.name.view());
    out.str("conf_name", session_.conf_name.view());
    out.str("game_id", session_.game_id.view());
    if (session_.phase == ApiPhase::Failed)
        out.str("reason", name(session_.reason));
}

namespace {

[[nodiscard]] std::string_view word(SlotSource source) noexcept {
    switch (source) {
        case SlotSource::Empty:
            return "empty";
        case SlotSource::User:
            return "user";
        case SlotSource::Remembered:
            return "remembered";
        case SlotSource::Script:
            return "script";
        case SlotSource::Start:
            return "start";
        case SlotSource::kCount:
            break;
    }
    return "empty";
}

}

void ApiTopics::write_media_(infra::JsonLineOut& out) const noexcept {
    out.digits("gen", slots_.conf_gen.text());
    out.begin_array("slots");
    for (const std::optional<SlotHolding>& slot : slots_.slots) {
        if (!slot)
            break;
        out.begin_object();
        out.str("kind", slot->row.kind == proto::FileRowKind::File ? "file" : "image");
        out.digits("index", slot->row.index.text());
        out.str("name", slot->name.view());
        out.str("source", word(slot->source));
        out.boolean("read_only", slot->read_only);
        out.end_object();
    }
    out.end_array();
}

void ApiTopics::write_menu_(infra::JsonLineOut& out) const noexcept {
    out.boolean("open", menu_.depth != infra::Tally{});
    out.str("page", name(menu_.page));
    out.digits("depth", menu_.depth.text());
    out.str("keys", name(menu_.keys));
}

void ApiTopics::write_timing_(infra::JsonLineOut& out) const noexcept {
    const auto window = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::nanoseconds{timing_.epoch_ns}
    );
    out.integer("window_ms", window.count());
    out.integer("rounds", timing_.steady.n);
    out.integer("avg_us", reactor::round_avg_us(timing_.steady));
    out.integer("over_1ms_steady", timing_.steady.over_1ms);
    out.integer("over_1ms_all", timing_.all_steady_over_1ms);
    out.digits("vsync_timeouts", vsync_timeouts_.text());
}

void ApiTopics::write_notice(infra::JsonLineOut& out, const NoticeLog::Next& next) const noexcept {
    const NoticeSeq seq = next.entry.seq;
    out.digits("rev", seq.text());
    out.begin_object("state");
    out.digits("seq", seq.text());
    NoticeWriter writer{out};
    if (seq == NoticeSeq{}) {
        writer.nothing();
    } else {
        infra::dispatch<infra::AllRouted>(next.entry.notice, writer);
    }
    out.digits("lost", next.lost.text());
    out.end_object();
}

}
