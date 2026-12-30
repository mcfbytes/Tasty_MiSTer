// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/picture_place_desk.h"

#include <algorithm>
#include <array>
#include <utility>

#include "app/prelude_composer.h"
#include "app/recents/ui_write_lane.h"
#include "app/staged_frame.h"
#include "app/video_stager.h"
#include "cores/share_root.h"
#include "infra/message_sum.h"
#include "proto/types.h"
#include "svc/card_dirs.h"
#include "svc/games_home.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr std::string_view kFileSuffix = "_vadjust.dat";

constexpr std::string_view kDefaultShare = "shared";
constexpr proto::FileSize kTableBytes{sizeof(svc::video::PicturePlaces::Blob)};

}

bool PicturePlaceDesk::toggle() noexcept {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    if (!available())
        return false;
    if (adjusting_) {
        keep();
    } else {
        adjusting_ = true;
    }
    return true;
}

void PicturePlaceDesk::keep() noexcept {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    if (!adjusting_)
        return;
    adjusting_ = false;
    keep_owed_ = true;
    ended_ = Ended::Kept;

    if (const auto seen = reports_.take_if_changed(w_.reports))
        last_ = *seen;
}

void PicturePlaceDesk::cancel() noexcept {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    if (!adjusting_)
        return;
    adjusting_ = false;
    place_owed_ = true;
    ended_ = Ended::Canceled;
}

svc::video::PlacePoll PicturePlaceDesk::poll() const noexcept {
    if (!available())
        return svc::video::PlacePoll::Off;
    return adjusting_ ? svc::video::PlacePoll::Hold : svc::video::PlacePoll::Watch;
}

void PicturePlaceDesk::on_load_edge(bool places) noexcept {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    stage_ = places ? Stage::Named : Stage::Off;
    adjusting_ = false;
    keep_owed_ = false;
    place_owed_ = false;
    ended_.reset();
    last_.reset();
    placed_ = {};
    source_ = Source::None;
    places_ = {};
    config_rel_.clear();
    shared_path_.clear();
}

void PicturePlaceDesk::load(const LoadInputs& in) {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    if (stage_ != Stage::Named || in.core.empty())
        return;
    config_rel_ = svc::card_rel({svc::kConfigDir, in.core});
    config_rel_.append(kFileSuffix);
    const std::string home = svc::find_games_dir(in.home, w_.vfs);
    shared_path_ = cores::share_root(
        {.home = home,
         .configured = in.shared_folder,
         .default_dir = kDefaultShare,
         .home_name = in.home}
    );
    shared_path_.push_back('/');
    shared_path_.append(in.core);
    shared_path_.append(kFileSuffix);
    stage_ = Stage::Ready;
}

void PicturePlaceDesk::on_geometry_edge() noexcept {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    if (!available())
        return;
    adjusting_ = false;
    place_owed_ = true;
}

void PicturePlaceDesk::service(VideoStager& wire, const PreludeComposer& composer) {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    if (!available())
        return;
    take_report_();
    place_(wire, composer);
}

void PicturePlaceDesk::abandon() {
    TASTY_SEAT_BODY(PicturePlaceDesk);
    if (keep_owed_ && last_)
        save_(*last_);
    keep_owed_ = false;
    adjusting_ = false;
    place_owed_ = false;
}

void PicturePlaceDesk::take_report_() {
    const auto report = reports_.take_if_changed(w_.reports);
    if (!report)
        return;
    if (std::exchange(keep_owed_, false))
        save_(kept_(*report));
    last_ = *report;
    if (!adjusting_ && report->measured() && report->status() != placed_)
        place_owed_ = true;
}

const svc::video::PlaceReport& PicturePlaceDesk::kept_(
    const svc::video::PlaceReport& next
) const noexcept {
    const bool left = last_ && !last_->mode().empty() && last_->mode() != next.mode();
    return left ? *last_ : next;
}

void PicturePlaceDesk::save_(const svc::video::PlaceReport& report) {
    if (source_ == Source::None)
        read_table_();
    if (!places_.store(report.mode(), report.edges()) || !w_.writes)
        return;
    const svc::video::PicturePlaces::Blob blob = places_.encode();
    (void)w_.writes->arm(config_rel_, blob);
}

void PicturePlaceDesk::place_(VideoStager& wire, const PreludeComposer& composer) {
    if (!place_owed_ || adjusting_ || !last_ || !last_->measured())
        return;
    if (!composer.idle() || !wire.may_stage())
        return;
    const auto bound = wire.bound_core();
    if (!bound)
        return;
    read_table_();
    if (!last_->mode().empty()) {
        const auto words = places_.find(last_->mode()).value_or(svc::video::PictureEdges{}).words();
        StagedFrame::TableChunk t{};
        t.op = svc::video::TableOp::PicturePlace;
        t.count = FrameWordCount::of_cut(words);
        std::ranges::copy(words, t.w.begin());
        if (!wire.stage(infra::make<StagedFrame>(t), bound->gen))
            return;
    }
    placed_ = last_->status();
    place_owed_ = false;
}

void PicturePlaceDesk::read_table_() {
    if (source_ == Source::Config)
        return;
    if (w_.vfs.probe().file_exists(shared_path_)) {
        source_ = Source::Shared;
        if (const auto bytes = svc::read_bounded(w_.vfs, shared_path_, kTableBytes))
            places_ = svc::video::PicturePlaces::decode(*bytes);
        return;
    }
    source_ = Source::Config;
    places_ = svc::video::PicturePlaces::decode(read_config_());
}

std::vector<std::byte> PicturePlaceDesk::read_config_() const {
    if (w_.writes && w_.writes->pending(config_rel_)) {
        const auto armed = w_.writes->peek(config_rel_);
        if (!armed)
            return {};
        return {armed->begin(), armed->end()};
    }
    auto bytes = svc::read_bounded(w_.vfs, config_rel_, kTableBytes);
    if (!bytes)
        return {};
    return std::move(*bytes);
}

}
