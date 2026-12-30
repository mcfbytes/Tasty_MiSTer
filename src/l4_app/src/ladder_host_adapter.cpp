// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ladder_host_adapter.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <span>
#include <utility>

#include "app/core_window_map.h"
#include "app/negotiated_core.h"
#include "app/owner_push.h"
#include "app/types.h"
#include "cores/registry.h"
#include "cores/share_root.h"
#include "infra/message_sum.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "os/raw_monotonic_clock.h"
#include "proto/save_stage_report.h"
#include "proto/save_stage_row.h"
#include "svc/games_home.h"

namespace mister::app {

namespace {

[[nodiscard]] bool resting(
    os::RawMonotonicClock::time_point at,
    os::RawMonotonicClock::time_point now,
    std::chrono::milliseconds window
) noexcept {
    return at == os::RawMonotonicClock::time_point{} || now - at >= window;
}

}

proto::ActKey LadderHostAdapter::next_act() noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return lent_.io.act_keys.next();
}

bool LadderHostAdapter::order(const proto::LinkOp& op) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (lent_.io.lane.granted() && lent_.io.lane.unplayed())
        return false;
    return push_dropping(lent_.io, op);
}

bool LadderHostAdapter::off_link() const noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return lent_.io.lane.granted();
}

Ex<proto::FileSize> LadderHostAdapter::send_off_link(const OffLinkSend& send) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!off_link() || lent_.io.lane.lost()) {
        lent_.io.lane.wait(OcramLaneWriter::Wait::None);
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }
    OcramLaneWriter& lane = lent_.io.lane;
    const FileTxLevel level = edges_.ftx_level_cell.sample().value;
    if (lent_.kept.framed != level.act) {
        if (!lane.open(level.params)) {
            await_lane_(OcramLaneWriter::Wait::Room, level.act);
            return proto::FileSize{};
        }
        lent_.kept.framed = level.act;
        lent_.kept.bar_shown = send.progress;
        if (lent_.kept.bar_shown)
            progress_(true);
    }
    const proto::FileSize taken = lane.data(send.bytes, link_width());
    if (taken.empty())
        await_lane_(OcramLaneWriter::Wait::Room, level.act);
    else
        lent_.kept.stall.moved();
    lent_.kept.window_sent = lent_.kept.window_sent + taken;
    if (lent_.kept.bar_shown)
        progress_(false);
    return taken;
}

void LadderHostAdapter::progress_(bool edge) noexcept {
    if (lent_.kept.window_total.empty())
        return;
    cores::Progress now{};
    if (!edge) {
        now = cores::Progress::of_bytes(
            {.done = lent_.kept.window_sent, .total = lent_.kept.window_total}
        );
        if (now.same_notch(lent_.kept.bar))
            return;
    }
    lent_.kept.bar = now;
    lent_.io.events.push(
        Event::ProgressUpdate{.progress = now},
        Event::Head{ERR_SITE(), {}, kUncaused}
    );
}

void LadderHostAdapter::close_bar_() noexcept {
    if (std::exchange(lent_.kept.bar_shown, false))
        progress_(true);
    lent_.kept.window_total = {};
}

void LadderHostAdapter::drop_window() noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    close_bar_();

    lent_.io.lane.wait(OcramLaneWriter::Wait::None);
    lent_.kept.stall.moved();
}

void LadderHostAdapter::await_lane_(OcramLaneWriter::Wait on, proto::ActKey window) noexcept {
    lent_.io.lane.wait(on);
    if (const auto tail = lent_.io.lane.tail())
        lent_.kept.stall.waits(window, *tail, edges_.clock);
}

bool LadderHostAdapter::fill_window(
    const hal::FabricRegion& row,
    std::span<const cores::WindowPiece> pieces
) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.windows)
        return false;
    CoreWindowMap map{edges_.aperture, *edges_.windows};
    auto mem = map.map(row);
    if (!mem)
        return false;
    for (const cores::WindowPiece& piece : pieces)
        if (!mem->write_at(piece.at, piece.bytes))
            return false;
    mem->handoff();
    return true;
}

OwnerIo& LadderHostAdapter::io() noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return lent_.io;
}

cores::IStagedCopy* LadderHostAdapter::stager() noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!lent_.stage || !lent_.stage->bound())
        return nullptr;
    return &*lent_.stage;
}

bool LadderHostAdapter::end_off_link() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!off_link() || lent_.io.lane.lost()) {
        drop_window();
        return true;
    }
    OcramLaneWriter& lane = lent_.io.lane;
    const FileTxLevel level = edges_.ftx_level_cell.sample().value;
    if (lent_.kept.framed != level.act) {
        if (!lane.open(level.params)) {
            await_lane_(OcramLaneWriter::Wait::Room, level.act);
            return false;
        }
        lent_.kept.framed = level.act;
    }
    if (lent_.kept.ended != level.act) {
        if (!lane.end()) {
            await_lane_(OcramLaneWriter::Wait::Room, level.act);
            return false;
        }
        lent_.kept.ended = level.act;
    }
    if (!lane.played()) {
        await_lane_(OcramLaneWriter::Wait::Played, level.act);
        return false;
    }
    lent_.kept.stall.moved();
    lane.close_window();
    close_bar_();
    return true;
}

Ex<proto::FileId> LadderHostAdapter::intern_bytes(
    std::span<const std::uint8_t> bytes,
    std::string_view ext,
    hal::FabricAddr load_addr
) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    std::vector<std::uint8_t> buf(bytes.begin(), bytes.end());
    auto id = lent_.io.inbox.intern_file(
        FileIntern{.bytes = std::move(buf), .ext = ext, .load_addr = load_addr}
    );
    if (!id)
        return std::unexpected(id.error());
    return *id;
}

Ex<proto::FileId> LadderHostAdapter::intern_piece(
    std::span<const std::uint8_t> bytes,
    std::string_view ext,
    proto::FileSize whole,
    proto::FileOffset at
) {
    TASTY_SEAT_BODY(LadderHostAdapter);

    if (off_link() && bytes.empty() && !whole.empty()) {
        close_bar_();
        lent_.kept.window_total = whole;
        lent_.kept.window_sent = {};
    }
    std::vector<std::uint8_t> buf(bytes.begin(), bytes.end());
    return lent_.io.inbox.intern_file(
        FileIntern{.bytes = std::move(buf), .ext = ext, .piece = {.whole = whole, .offset = at}}
    );
}

Ex<proto::FileId> LadderHostAdapter::intern_path(std::string_view path, proto::FileSize size) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    auto id = lent_.io.inbox.intern_file_path(path, size);
    if (!id)
        return std::unexpected(id.error());
    lent_.io.tally.images_sized.add();
    return *id;
}

cores::FileTxAnswer LadderHostAdapter::payload_answer(proto::ActKey16 act) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    const FileTxLevel level = edges_.ftx_level_cell.sample().value;
    if (!act || !level.payload || level.act != act.widen())
        return cores::FileTxAnswer::Pending;
    return level.open ? cores::FileTxAnswer::Served : cores::FileTxAnswer::Dropped;
}

bool LadderHostAdapter::order_load_facts(std::span<const std::uint8_t> facts) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (lent_.io.inbox.ring().size() >= proto::kLinkTxCapacity)
        return false;

    return lent_.io.inbox.push_load_facts(facts, {}).has_value();
}

std::size_t LadderHostAdapter::link_in_flight() const noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return lent_.io.inbox.ring().size();
}

hal::Width LadderHostAdapter::link_width() const noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return lent_.negotiated.link_width();
}

cores::MountStatus LadderHostAdapter::mount_status() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return edges_.mount_status_cell.sample().value;
}

bool LadderHostAdapter::order_walk(proto::IoIndex slot, std::string_view path, proto::ActKey gen) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (belt_.walk_barred)
        return false;
    WalkAsk ask{.slot = slot, .gen = gen};
    if (walk_ || !ask.path.assign(path)) {
        lent_.io.tally.files_failed.add();
        return false;
    }
    walk_ = std::move(ask);
    return true;
}

cores::MountStatus LadderHostAdapter::walk_status() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return belt_.walk;
}

bool LadderHostAdapter::order_savestates(std::string_view image, proto::ActKey gen) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    const auto& conf = lent_.negotiated.conf_str();
    if (!conf || !conf->savestate().has_value())
        return false;
    const bool service = edges_.save_state_asks
        && edges_.save_state_facts
        && edges_.save_state_facts->generation().held();
    SaveStateAttach::Ask ask{
        .decl = *conf->savestate(),
        .folder = lent_.negotiated.folders().save,
        .former = lent_.negotiated.folders().former,
        .load_hint = lent_.negotiated.made_with_manifest() ? cores::LoadHint::XmlManifest
                                                           : cores::LoadHint::None,
        .act = gen
    };
    if (!service || !ask.rom_path.assign(image) || !edges_.save_state_asks->push(ask)) {
        lent_.io.tally.savestate_refusals.add();
        return false;
    }
    return true;
}

proto::ActKey LadderHostAdapter::savestates_answered() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return edges_.save_state_facts ? edges_.save_state_facts->sample().value.answered
                                   : proto::ActKey{};
}

cores::SaveExtent LadderHostAdapter::save_extent() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return edges_.save_extent_cell.sample().value;
}

cores::SaveLoad LadderHostAdapter::save_load() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return edges_.save_load_cell.sample().value;
}

bool LadderHostAdapter::saves_quiet(std::chrono::milliseconds window) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.save_stages)
        return true;
    const auto report = edges_.save_stages->sample();
    if (!report)
        return false;
    const os::RawMonotonicClock::time_point now = edges_.clock.now();
    return std::ranges::all_of(report.value.rows, [&](const proto::SaveStageRow& row) {
        return resting(row.last_write, now, window) && resting(row.last_read, now, window);
    });
}

bool LadderHostAdapter::images_quiet(std::chrono::milliseconds window) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.save_stages)
        return true;
    const auto report = edges_.save_stages->sample();
    return report && resting(report.value.summary.last_image_write, edges_.clock.now(), window);
}

std::optional<svc::disc::DiscGeometry> LadderHostAdapter::disc_geometry() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.disc_geometry)
        return svc::disc::DiscGeometry{};
    const auto sample = edges_.disc_geometry->sample();
    if (!sample)
        return std::nullopt;
    return sample.value;
}

proto::StatusWord LadderHostAdapter::status_word() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return edges_.status_cell.sample().value;
}

std::optional<proto::FieldValue> LadderHostAdapter::option_choice(cores::OptionTag tag) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    const OptionTable table = edges_.option_cell.sample().value;
    const auto rows = std::span(table.rows).first(table.count);
    const auto row = std::ranges::find_if(rows, [tag](const OptionTable::Row& r) {
        return r.decl.has_value() && r.decl->id == tag;
    });
    if (row == rows.end())
        return std::nullopt;
    return proto::FieldValue{row->current};
}

bool LadderHostAdapter::option_greyed(cores::OptionTag tag) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    const OptionTable table = edges_.option_cell.sample().value;
    const auto rows = std::span(table.rows).first(table.count);
    const auto row = std::ranges::find_if(rows, [tag](const OptionTable::Row& r) {
        return r.decl.has_value() && r.decl->id == tag;
    });
    return row != rows.end() && row->dimmed;
}

std::span<const std::byte> LadderHostAdapter::config_value(std::span<std::byte> dst) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.config_value_cell)
        return {};
    const auto sample = edges_.config_value_cell->sample();
    if (!sample)
        return {};
    const std::span<const std::byte> value = sample.value.view();
    if (value.empty() || dst.size() < value.size())
        return {};
    std::ranges::copy(value, dst.begin());
    return dst.first(value.size());
}

bool LadderHostAdapter::boot_screen() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    return edges_.config_cell.sample().value.bootscreen();
}

bool LadderHostAdapter::key_held(svc::EvdevCode code) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.held_keys)
        return false;
    const auto sample = edges_.held_keys->sample();
    return sample && sample.value.contains(code);
}

bool LadderHostAdapter::start_nic(svc::NicLink link) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.nic)
        return true;
    const infra::OptRef<const cores::CoreFactory> row = lent_.negotiated.load_row();
    if (!row || !row->has_nic())
        return true;
    return edges_.nic->push(
        infra::make<svc::NicControl>(svc::NicControl::Start{.make = row->make_nic, .link = link})
    );
}

bool LadderHostAdapter::relink_nic(svc::NicLink link) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.nic)
        return true;
    const infra::OptRef<const cores::CoreFactory> row = lent_.negotiated.load_row();
    if (!row || !row->has_nic())
        return true;

    const std::array relink{
        infra::make<svc::NicControl>(svc::NicControl::Stop{}),
        infra::make<svc::NicControl>(
            svc::NicControl::Start{.make = row->make_nic, .link = link, .picked = true}
        )
    };
    return edges_.nic->push_all(relink);
}

void LadderHostAdapter::game_identified(
    std::string_view image,
    const svc::disc::DiscIdText& serial
) {
    TASTY_SEAT_BODY(LadderHostAdapter);
    GameId id{};
    (void)id.file.assign(infra::basename(image));
    (void)id.serial.assign(serial.view());
    id.enabled = edges_.config_cell.sample().value.log_file_entry();
    edges_.game_id_cell.publish(id);
}

void LadderHostAdapter::reset_share() {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!edges_.share_grant || !edges_.vfs)
        return;
    const auto row = lent_.negotiated.load_row();
    if (!row || !row->profile.share || !edges_.aperture.sourced())
        return;
    const cores::ShareRow& share = *row->profile.share;
    ShareGrant::Open next = lent_.kept.share.value_or(ShareGrant::Open{});
    if (lent_.kept.open_live) {
        next.reset = next.reset.next();
    } else {
        next.open = next.open.next();
        next.reset = next.reset.next();
    }
    next.make = row->make_share_host;
    next.bytes = share.bytes;
    next.poll = share.poll;
    const auto page = share.page.address_in(row->profile.windows, edges_.aperture.fabric_base);

    const std::string_view home_name = lent_.negotiated.folders().home.view();

    const std::string home = svc::find_games_dir(home_name, *edges_.vfs);
    const svc::ConfigSnapshot cfg = edges_.config_cell.sample().value;
    const cores::ShareRootRule rule{
        .home = home,
        .configured = cfg.shared_folder(),
        .default_dir = share.default_dir,
        .home_name = home_name
    };
    const std::string root = cores::share_root(rule);
    if (!page || !next.root.assign(root)) {
        lent_.kept.open_live = false;
        lent_.kept.share = std::move(next);
        publish_closed_();
        return;
    }
    next.page = *page;
    ShareGrant grant;
    grant.want = next;
    edges_.share_grant->publish(grant);
    lent_.kept.share = std::move(next);
    lent_.kept.open_live = true;
    if (edges_.io_wake)
        edges_.io_wake->flag().kick();
}

void LadderHostAdapter::close_share() noexcept {
    TASTY_SEAT_BODY(LadderHostAdapter);
    if (!lent_.kept.open_live)
        return;
    lent_.kept.open_live = false;
    publish_closed_();
}

void LadderHostAdapter::publish_closed_() noexcept {
    if (!edges_.share_grant)
        return;
    edges_.share_grant->publish(ShareGrant{});
    if (edges_.io_wake)
        edges_.io_wake->flag().kick();
}

}
