// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/session_owner.h"

#include <fcntl.h>
#include <linux/input-event-codes.h>

#include <chrono>

#include <algorithm>
#include <array>
#include <cstring>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "app/xml_kind.h"
#include "app/conf_str_cell.h"
#include "app/owner_push.h"
#include "app/ini_parse.h"
#include "app/link_event_dispatch.h"
#include "app/link_rows.h"
#include "app/mra_facts.h"
#include "app/bitstream_resolve.h"
#include "app/front_end_image.h"
#include "app/load_request.h"
#include "app/remembered_path.h"
#include "app/run_policy.h"
#include "app/sdram_size_code.h"
#include "app/stream_io.h"
#include "app/ui_admission.h"
#include "app/ui_request_dispatch.h"
#include "app/config_apply.h"
#include "app/event.h"
#include "cores/boot_asset.h"
#include "cores/core_folders.h"
#include "cores/former_save.h"
#include "cores/host_policy.h"
#include "cores/ladder_context.h"
#include "cores/load_choice.h"
#include "cores/loader.h"
#include "cores/payload_pieces.h"
#include "cores/addressed_load.h"
#include "cores/manifest_doc_role.h"
#include "cores/registry.h"
#include "cores/save_probe_rows.h"
#include "infra/byte_view.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/path_parts.h"
#include "hal/boot_handoff.h"
#include "hal/sdram_cfg.h"
#include "infra/prelude.h"
#include "os/local_time.h"
#include "proto/conf_str.h"
#include "proto/types.h"
#include "proto/link_op.h"
#include "proto/rtc_image.h"
#include "proto/rtc_image_at.h"
#include "svc/alt_ini_index.h"
#include "svc/card_dirs.h"
#include "svc/file.h"
#include "svc/types.h"
#include "svc/search_policy.h"
#include "svc/vfs.h"
#include "svc/asset_name.h"

namespace mister::app {
namespace {

[[nodiscard]] phase::Facts facts_of(
    const CoreSwitch& sw,
    const NegotiatedCore& nc,
    const BoardReboot& reboot,
    Errc why
) noexcept {
    const auto& owed = reboot.owed();
    return phase::Facts{
        .gen = sw.bind_generation(),
        .loaded = sw.pending_step_arg().loaded,
        .conf_gen = nc.conf_scope().gen,
        .why = why,
        .cold = owed ? owed->cold : true,
        .standing = sw.switch_standing()
    };
}

[[nodiscard]] CoreBuilder builder_over(
    const SessionOwner::Link& link,
    infra::OptRef<OcramLaneWriter> lane,
    CoreBuilder::StageCells stages
) noexcept {
    const CoreBuilder::Wiring wiring{
        .bay = link.factory.bay,
        .releases = link.factory.bay_releases,
        .terms = link.factory.core_terms,
        .counts_cell = link.crossings.cells.bay_counts,
        .ocram_window = link.board.ocram_window,
        .ocram_platform = link.board.ocram_platform,
        .ocram_mapped = link.board.ocram_mapped,
        .ocram_delay = link.board.ocram_delay,
        .ocram_reset = link.board.ops.reset,
        .download_lane = lane,
        .sectors = link.factory.sectors,
        .osds = link.factory.osds,
        .sys = link.factory.sys,
        .pads = link.factory.pads,
        .stages = stages,
        .lw_reach = link.board.lw_reach
    };
    return link.factory.doorbell_source
        ? CoreBuilder::over_source(wiring, *link.factory.doorbell_source)
        : CoreBuilder::on_board(wiring);
}

}

SessionOwner::Link OwnerBorrows::link() const noexcept {
    return SessionOwner::Link{
        .crossings =
            {.inbox = inbox,
             .rx = rx,
             .owner_events = owner_events,
             .main_wake = main_wake,
             .main_doorbells = main_doorbells,
             .io_wake = io_wake,
             .pauses = pauses,
             .cells = cells},
        .board =
            {.ops = ops,
             .boot_handoff = boot_handoff,
             .programmer = programmer,
             .fabric_cell = fabric_cell,
             .aperture = aperture,
             .ocram_window = ocram_window,
             .ocram_platform = ocram_platform,
             .ocram_mapped = ocram_mapped,
             .ocram_delay = ocram_delay,
             .pin_levels = pin_levels,
             .clock = clock,
             .link_standing = link_standing,
             .link_lender = link_lender,
             .lw_reach = lw_reach},
        .storage =
            {.vfs = vfs,
             .window_map = window_map,
             .status_cell = status_cell,
             .mount_status_cell = mount_status_cell,
             .save_extent_cell = save_extent_cell,
             .save_load_cell = save_load_cell,
             .remount_cell = remount_cell,
             .mount_reads_cell = mount_reads_cell,
             .mount_refusal_cell = mount_refusal_cell,
             .file_tx_level_cell = file_tx_level_cell,
             .session_level_cell = session_level_cell,
             .save_state_asks = save_state_asks,
             .save_state_facts = save_state_facts,
             .save_stages = save_stages},
        .services =
            {.config_cell = config_cell,
             .ini_cell = ini_cell,
             .video_ini_cell = video_ini_cell,
             .ini_problems_cell = ini_problems_cell,
             .core_mode_cell = core_mode_cell,
             .identity_record_cell = identity_record_cell,
             .conf_str_cell = conf_str_cell,
             .cheat_catalog_cell = cheat_catalog_cell,
             .ladder_cell = ladder_cell,
             .option_cell = option_cell,
             .launcher_demand = launcher_demand,
             .launcher_wake = launcher_wake,
             .stdout_routing = stdout_routing,
             .osd_mask_cell = osd_mask_cell,
             .menu_focus_cell = menu_focus_cell,
             .config_value_cell = config_value_cell,
             .share_grant = share_grant,
             .nic = nic,
             .log_lane = log_lane,
             .companion_binds = companion_binds,
             .servant_settled = servant_settled,
             .save_owners = save_owners,
             .services_view = services_view,
             .host_paths = host_paths,
             .slot_occupancy = slot_occupancy,
             .bootcore = bootcore,
             .display_id = display_id,
             .load_choice = load_choice,
             .uart_view = uart_view,
             .manifest = manifest,
             .input_rules = input_rules,
             .held_keys = held_keys},
        .factory = {
            .bay = bay,
            .bay_releases = bay_releases,
            .core_terms = core_terms,
            .doorbell_source = doorbell_source,
            .sectors = sectors,
            .osds = osds,
            .sys = sys,
            .pads = pads
        }
    };
}

constexpr infra::ParkTimeout kLastOrderRetryMs{1};

constexpr infra::ParkTimeout kLendRetryMs{10};
constexpr std::chrono::milliseconds kLendWaitBound{9'000};

constexpr infra::ParkTimeout kStagePollMs{10};

constexpr infra::ParkTimeout kPieceRetryMs{5};

constexpr int kHoldSamples = 8;

static_assert(
    cores::PayloadPieces::kAhead + InternedFile::kHeldOps + 1 < InternedFile::kMaxLiveFiles
);

SessionOwner::SessionOwner(SwitchPark& park, const Link& link) noexcept
    : park_(park),
      pauses_(link.crossings.pauses),
      inbox_(link.crossings.inbox),
      rx_(link.crossings.rx),
      cells_(link.crossings.cells),
      link_standing_(link.board.link_standing),
      link_lender_(link.board.link_lender),
      identity_record_cell_(link.services.identity_record_cell),
      ini_(
          link.services.config_cell,
          link.services.ini_cell,
          CoreIni::Outputs{
              .video_ini = link.services.video_ini_cell,
              .problems = link.services.ini_problems_cell,
              .cells = cells_.ini,
              .input_rules = infra::OptRef{link.services.input_rules}
          },
          link.storage.vfs,
          link.board.ops.sleeper,
          link.board.boot_handoff
      ),
      owner_events_(link.crossings.owner_events.producer()),
      cheat_catalog_cell_(link.services.cheat_catalog_cell),
      status_cell_(link.storage.status_cell),
      mount_status_cell_(link.storage.mount_status_cell),
      save_extent_cell_(link.storage.save_extent_cell),
      clock_(link.board.clock),
      programmer_(link.board.programmer),
      readiness_(link.board.pin_levels, programmer_, cells_.counts.recover_polls),
      vfs_(link.storage.vfs),
      card_(link.storage.vfs),
      ladder_(inbox_, link.services.ladder_cell, tally_, vfs_, clock_),
      negotiated_(rx_, link.services.conf_str_cell, vfs_, inbox_),
      mounts_(
          MountQueue::Wiring{
              .vfs = vfs_,
              .inbox = inbox_,
              .events = link.crossings.owner_events,
              .refusals = link.storage.mount_refusal_cell,
              .clock = clock_,
              .ladder = ladder_,
              .negotiated = negotiated_,
              .owner_tally = tally_,
              .window_map = link.storage.window_map,
              .aperture = link.board.aperture
          }
      ),
      servants_(
          ServantMounts::Wiring{
              .vfs = vfs_,
              .clock = clock_,
              .remount = link.storage.remount_cell,
              .reads = link.storage.mount_reads_cell
          }
      ),
      save_owners_(
          SaveOwnerMounts::Wiring{.vfs = vfs_, .owners = link.services.save_owners, .inbox = inbox_}
      ),
      launcher_(vfs_),
      cell_(link.board.fabric_cell),
      aperture_(link.board.aperture),
      ops_(link.board.ops),
      bind_(inbox_, tally_, vfs_, ops_.sleeper),
      saves_(
          ConfigSaves::Wiring{
              .inbox = inbox_,
              .rx = rx_,
              .tally = tally_,
              .owner_events = link.crossings.owner_events,
              .vfs = vfs_,
              .status_cell = status_cell_,
              .negotiated = negotiated_,
              .sleeper = ops_.sleeper,
              .config_slot = cells_.config_slot
          }
      ),
      settings_(
          SettingsWriter::Wiring{
              .vfs = vfs_,
              .ini = link.services.ini_cell,
              .core_ini = ini_,
              .tally = tally_,
              .owner_events = link.crossings.owner_events
          }
      ),
      live_(
          LiveApply::Wiring{
              .core_ini = ini_,
              .writer = settings_,
              .core_mode = link.services.core_mode_cell,
              .link = inbox_,
              .owner_events = link.crossings.owner_events,
              .tally = tally_,
              .clock = clock_,
              .display_id = infra::OptRef{link.services.display_id}
          }
      ),
      bootcore_(BootcoreOwner::Wiring{.vfs = vfs_, .offer = infra::OptRef{link.services.bootcore}}),
      slot_occupancy_(link.services.slot_occupancy),
      load_choice_(link.services.load_choice),
      uart_view_(link.services.uart_view),
      manifest_(link.services.manifest),
      host_desk_(link.services.host_paths, link.services.services_view),
      companion_(
          vfs_,
          negotiated_,
          tally_,
          aperture_.fabric_base,
          servant_gens_,
          infra::OptRef{link.services.companion_binds}
      ),
      machine_(
          MachineServant::Wiring{
              .negotiated = negotiated_,
              .tally = tally_,
              .gens = servant_gens_,
              .keys = act_keys_,
              .settled = link.services.servant_settled,
              .binds = infra::OptRef{link.services.companion_binds}
          }
      ),
      window_map_(link.storage.window_map),
      ftx_level_cell_(link.storage.file_tx_level_cell),
      session_level_cell_(link.storage.session_level_cell),
      download_lane_(
          OcramLaneWriter::Wiring{
              .doorbells = link.crossings.main_doorbells,
              .inbox = infra::OptRef<const LinkTxChannel<SeatTag::Main>>{inbox_}
          }
      ),
      stage_(
          LwStageEndpoint::Wiring{
              .grant = cells_.stage_grant,
              .route = cells_.stage_route,
              .lease = cells_.stage_lease,
              .map = window_map_,
              .aperture = aperture_
          }
      ),
      belt_(
          RungEdges{
              .inbox = inbox_,
              .level = ftx_level_cell_,
              .events = owner_events_,
              .window_map = window_map_,
              .aperture = aperture_,
              .vfs = vfs_,
              .windows = windows_,
              .clock = clock_,
              .notices = cells_.core_notice,
              .lane = infra::OptRef{download_lane_}
          },
          tally_
      ),
      content_(
          ContentPick::Wiring{
              .inbox = inbox_,
              .ftx_level_cell = ftx_level_cell_,
              .events = link.crossings.owner_events,
              .vfs = vfs_,
              .window_map = window_map_,
              .negotiated = negotiated_,
              .mounts = mounts_,
              .ladder = ladder_,
              .belt = belt_,
              .owner_tally = tally_,
              .act_keys = act_keys_,
              .status_cell = status_cell_,
              .aperture = aperture_,
              .windows = windows_,
              .notices = cells_.core_notice,
              .lane = infra::OptRef<const OcramLaneWriter>{download_lane_},
              .held_keys = link.services.held_keys
          }
      ),
      save_state_facts_(link.storage.save_state_facts),
      ladder_host_(
          LadderHostAdapter::Edges{
              .inbox = inbox_,
              .tally = tally_,
              .act_keys = act_keys_,
              .ftx_level_cell = ftx_level_cell_,
              .negotiated = negotiated_,
              .status_cell = status_cell_,
              .mount_status_cell = mount_status_cell_,
              .save_extent_cell = save_extent_cell_,
              .save_load_cell = link.storage.save_load_cell,
              .option_cell = link.services.option_cell,
              .save_state_asks = infra::OptRef{link.storage.save_state_asks},
              .save_state_facts = infra::OptRef{save_state_facts_},
              .belt = belt_,
              .config_cell = link.services.config_cell,
              .game_id_cell = cells_.game_id,
              .clock = clock_,
              .config_value_cell = infra::OptRef{link.services.config_value_cell},
              .held_keys = link.services.held_keys,
              .nic = link.services.nic,
              .share_grant = infra::OptRef{link.services.share_grant},
              .io_wake = link.crossings.io_wake,
              .vfs = infra::OptRef<const svc::Vfs>{link.storage.vfs},
              .aperture = link.board.aperture,
              .lane = infra::OptRef{download_lane_},
              .stage = infra::OptRef{stage_},
              .windows = infra::OptRef{window_map_},
              .events = owner_events_
          }
      ),
      builder_(builder_over(
          link,
          infra::OptRef{download_lane_},
          CoreBuilder::StageCells{.grant = cells_.stage_grant, .lease = cells_.stage_lease}
      )),
      osd_mask_cell_(link.services.osd_mask_cell),
      menu_focus_cell_(link.services.menu_focus_cell),
      director_(link.storage.save_stages, link.board.clock, cells_.save_director),
      reboot_(
          clock_,
          inbox_,
          tally_,
          director_,
          link.board.boot_handoff,
          link.board.ops.reset,
          link.board.ops.sleeper
      ),
      switch_(
          CoreSwitch::Wiring{
              .park = park_,
              .inbox = inbox_,
              .clock = clock_,
              .programmer = programmer_,
              .vfs = vfs_,
              .builder = builder_,
              .readiness = readiness_,
              .reboot = reboot_,
              .events = link.crossings.owner_events,
              .owner_tally = tally_
          }
      ),
      log_(link.services.log_lane.producer()),
      pin_levels_(link.board.pin_levels),
      cmos_(clock_) {
    (void)front_end_image_.assign(kFrontEndImage);
    handoff_ = link.board.boot_handoff;
    if (link.services.stdout_routing)
        enable_stdout_routing();
    launcher_.bind(link.services.launcher_demand, link.services.launcher_wake);
    publish_fabric_();
    host_desk_.publish();
}

Ex<void> SessionOwner::silence_stdout_for_boot() {
#ifndef NDEBUG

    if (seats_live_) {
        fatal(
            Error{Errc::negotiation, ERR_SITE(), 0},
            "silence_stdout_for_boot after the boot pump is sealed"
        );
    }
#endif
    if (!stdout_armed_)
        return {};
    return stdout_router_.install_initial_silence();
}

void SessionOwner::apply_run_policy(const RunPolicy& policy) noexcept {
    if (policy.replay_ini)
        ini_.arm_replay(*policy.replay_ini);
    (void)replay_save_root_.assign(policy.save_root.view());
    remembered_files_ = policy.remembered;
}

void SessionOwner::serve_pauses(infra::SeatSet live) noexcept {
    for (const SeatTag seat : xthread::PauseLatches::kSeats) {
        if (!live.contains(seat))
            continue;
        if (const infra::OptRef<xthread::PauseLatch> latch = pauses_.find(seat); latch) {
            switch_.grant_pause(hal::seat_of(hal::kSeatPolicyTable, seat), *latch);
        }
    }
}

void SessionOwner::on_seats_live() noexcept {
    before_seats_ = false;
    seats_live_ = true;
}

infra::OptRef<const launcher::LauncherProfile> SessionOwner::launcher() const noexcept {
    return launcher_.profile();
}

void SessionOwner::order_exit_commits() noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    if (director_.order_first_commits() || director_.order_first_commits())
        return;
    (void)log_.push(LogRec::Refusal{Errc::busy, ERR_SITE()}, log_now_());
}

bool SessionOwner::reboot_owed() const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    return reboot_.owed().has_value();
}

bool SessionOwner::restart_due() const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    return reboot_.restart_due();
}

unsigned SessionOwner::tick() {

    download_lane_.serve_line();
    unsigned acks = 0;
    for (const MainPassStep& s : kMainPassSteps) {
        const std::optional<unsigned> took = run_(s.step);
        if (!took)
            break;
        acks += *took;
    }
    return acks;
}

std::optional<unsigned> SessionOwner::run_(MainPassStep::Step step) {
    using S = MainPassStep::Step;
    switch (step) {
        case S::Reap:
            builder_.reap();
            stage_.serve();
            return 0u;
        case S::Scripts:
            scripts_.pump();
            return 0u;
        case S::Reboot:
            if (!reboot_.watch())
                return 0u;
            publish_fabric_();
            return std::nullopt;
        case S::LastOrder:
            (void)switch_.push_last_order();
            return 0u;
        case S::HeldLoad:
            if (switch_.retry_held_load(*this))
                minted_(phase::Stimulus::LoadCore);
            return 0u;
        case S::Belt:
            belt_.step(*this, ladder_host_);
            mounts_.after_content_tx(*this);
            order_end_loading_();
            return 0u;
        case S::Servants:
            step_servants_();
            return 0u;
        case S::SaveStages:
            if (const auto edge = director_.step(save_facts_()))
                order_probe_(*edge);
            return 0u;
        case S::ParkAcks:
            return switch_.take_park_acks();
        case S::Program:
            program_();
            return 0u;
        case S::Scanout:
            programmer_.serve_scanout();
            return 0u;
        case S::StartBound:
            watch_start_();
            return 0u;
        case S::Bridge:
            watch_bridge_();
            return 0u;
        case S::SessionFate:
            watch_session_fate_();
            return 0u;
        case S::FrontEnd:
            fall_back_to_front_end_();
            return 0u;
        case S::LauncherSwap:
            swap_launcher_();
            return 0u;
        case S::Readiness:
            watch_readiness_();
            return 0u;
        case S::Live:
            live_.tick();
            reload_if_owed_();
            return 0u;
        case S::Clock:
            refresh_clock_();
            return 0u;
        case S::Fabric:
            publish_fabric_();
            return 0u;
        case S::Upkeep:
            upkeep_();
            return 0u;
        case S::kCount:
            break;
    }
    std::unreachable();
}

void SessionOwner::program_() {
    if (lend_wait_)
        return resume_lend_wait_();
    if (rebooting_() && switch_.switch_standing() && !switch_.last_order_owed())
        end_rebooting_switch_();
    const auto b = switch_.try_program(*this);

    if (!b)
        return;
    if (b->program == CoreSwitch::Programmed::Failed)
        log_program_failed_();

    LendAnswer lend{};
    if (b->program != CoreSwitch::Programmed::Failed && link_stands_by_())
        lend = rearm_link_(switch_.bind_generation());
    if (!rebooting_()) {
        phase_edge_(
            b->opened == CoreSwitch::Barrier::Opened::Expired ? phase::Stimulus::PauseExpired
                                                              : phase::Stimulus::ParkComplete
        );
        if (lend.kind == LendAnswer::Kind::Pending) {
            lend_wait_ = LendWait{
                .gen = switch_.bind_generation(),
                .bound = os::Deadline::in(clock_, kLendWaitBound),
                .barrier = *b,
                .arg = {}
            };
            return;
        }
    } else if (lend.kind == LendAnswer::Kind::Pending) {
        lend = LendAnswer{LendAnswer::Kind::Refused, Errc::link_absent};
    }
    settle_program_(*b, lend, !rebooting_());
}

void SessionOwner::settle_program_(const CoreSwitch::Barrier& b, LendAnswer lend, bool fire_edge) {
    const bool unlinked = lend.kind == LendAnswer::Kind::Refused;
    if (fire_edge) {

        phase::Facts f = facts_of(switch_, negotiated_, reboot_, Errc::negotiation);
        f.bound = os::Deadline::in(clock_, start_bound_);
        const phase::Stimulus on = b.program == CoreSwitch::Programmed::Failed
            ? phase::Stimulus::ProgramFailed
            : unlinked ? phase::Stimulus::ProgramUnlinked
                       : phase::Stimulus::ProgramOk;
        judge_(phase_.take(on, f), on);
    }
    if (b.program == CoreSwitch::Programmed::Failed)
        return;

    if (unlinked) {
        switch_.end(proto::LinkOp::AbortSwitch{.why = lend.why, .gen = switch_.bind_generation()});
        return;
    }
    release_and_await_identity_(switch_.bind_generation());
}

void SessionOwner::resume_lend_wait_() {
    LendAnswer a = rearm_link_(lend_wait_->gen);
    if (a.kind == LendAnswer::Kind::Pending && lend_wait_->bound.expired(clock_))
        a = LendAnswer{LendAnswer::Kind::Refused, Errc::fabric_memory};
    if (a.kind == LendAnswer::Kind::Pending)
        return;
    const LendWait done = *lend_wait_;
    lend_wait_.reset();
    if (done.barrier)
        settle_program_(*done.barrier, a, !rebooting_());
    else
        finish_boot_start_(done.arg, a);
}

void SessionOwner::swap_launcher_() {
    const auto req = launcher_.swap_to_image(
        LauncherLatch::SwapGate{.held = launcher_swap_held_(), .room = launcher_swap_room_()}
    );
    if (!req)
        return;
    if (rebooting_()) {
        refuse_rebooting_(phase::Stimulus::LoadCore);
    } else if (switch_.ask(*req, kUncaused, *this) == CoreSwitch::Asked::Yes) {
        minted_(phase::Stimulus::LoadCore);
    }
}

void SessionOwner::watch_readiness_() {
    const ReadinessWatch::SwitchView sw{
        .standing = switch_.switch_standing(),
        .programmed = switch_.switch_programmed()
    };
    phase_after_watch_(readiness_.watch_readiness(sw, *this));
}

template <class A>
bool SessionOwner::admit_(const A& req, CorrelationTag tag) noexcept {
    constexpr UiAdmission row = ui_admission<A>();
    static_assert(!row.bespoke, "a bespoke arm runs its own prelude");
    if (row.gate_switch && switch_.refuse_in_switch(A::kKind, tag))
        return false;
    if (row.gate_load && refuse_in_load_(A::kKind, tag))
        return false;
    if constexpr (row.scoped != UiAdmission::Scope::None) {
        const bool live = row.scoped == UiAdmission::Scope::LiveSession;
        std::optional<Errc> why;
        if (live && !negotiated_.core_live())
            why = Errc::core_load;
        else if ((live && !negotiated_.conf_str()) || !negotiated_.in_scope(req.scope))
            why = Errc::stale;
        if (!why)
            return true;
        if (row.refuse_via == UiAdmission::Refusal::FileAsk)
            refuse_file_ask(A::kKind, tag, *why);
        else
            publish_refusal(A::kKind, *why, tag);
        return false;
    }
    return true;
}

void SessionOwner::on(const UiRequest::LoadCore& req, const UiRequest::Head& head) {
    if (rebooting_())
        refuse_rebooting_(phase::Stimulus::LoadCore);
    if (!admit_(req, head.tag))
        return;
    if (!switch_.on_load_core(launcher_.alias(req), head.tag, *this))
        return;
    minted_(phase::Stimulus::LoadCore);
    if (const auto eta = forecast_load(vfs_, req); eta && head.tag != kUncaused)
        owner_events_.push(
            Event::LoadForecast{.estimate = *eta},
            Event::Head{ERR_SITE(), {}, head.tag}
        );
}

template <RoutedTo<UiTarget::Saves> A>
void SessionOwner::hand_to_sink_(const A& req, const UiRequest::Head& head) {
    saves_.on(req, head);
}

template <RoutedTo<UiTarget::Live> A>
void SessionOwner::hand_to_sink_(const A& req, const UiRequest::Head& head) {
    live_.on(req, head);
}

template <RoutedTo<UiTarget::HostEdits> A>
void SessionOwner::hand_to_sink_(const A& req, const UiRequest::Head& head) {
    const std::optional<Event::HostEdited> edited = host_desk_.on(req, head);
    if (edited)
        answer_host_edit_(*edited, head.tag);
    host_desk_.publish();
    if (edited && moves_root(edited->edit, edited->verdict)) {
        reboot_.settle_restart();
        phase_edge_(phase::Stimulus::Reboot);
    }
}

template <RoutedTo<UiTarget::Scripts> A>
void SessionOwner::hand_to_sink_(const A& req, const UiRequest::Head& head) {
    if (const std::optional<Errc> refused = scripts_.on(req, head))
        publish_refusal(A::kKind, *refused, head.tag);
}

void SessionOwner::turned_away_(const UiRequest::RunScript&, const UiRequest::Head& head) noexcept {
    scripts_.refuse(head.tag);
}

template <SinkRouted A>
void SessionOwner::on(const A& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return turned_away_(req, head);
    hand_to_sink_(req, head);
}

template void SessionOwner::on(const UiRequest::SaveConfig&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::SaveDips&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::SaveCoreConfig&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::ResetCoreDefaults&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::SetServiceSwitch&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::SetTimeZone&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::SetStorageDevice&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::ReadServices&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::TrialSetting&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::TrialEnd&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::RunScript&, const UiRequest::Head&);
template void SessionOwner::on(const UiRequest::StopScript&, const UiRequest::Head&);

void SessionOwner::on(const UiRequest::LoadCoreConfig& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    load_core_config_(req.slot, head.tag);
}

void SessionOwner::on(const UiRequest::LoadFile& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    stage_choice_(req, head.tag);

    finish_pick_(
        UiRequest::LoadFile::kKind,
        head.tag,
        content_.load_file(
            UiRequest::LoadFile::kKind,
            req,
            head.tag,
            per_start_.boot_restore,
            negotiated_.take_ram_image(),
            per_start_.loading.phase()
        )
    );
}

void SessionOwner::on(const UiRequest::LoadFileByDigit& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    finish_pick_(
        UiRequest::LoadFileByDigit::kKind,
        head.tag,
        content_.load_file(
            UiRequest::LoadFileByDigit::kKind,
            req,
            head.tag,
            per_start_.boot_restore,
            negotiated_.take_ram_image(),
            per_start_.loading.phase()
        )
    );
}

void SessionOwner::on(const UiRequest::LoadRamImage& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    if (req.recipe.size() == 0) {
        tally_.ram_images_declined.add();
        owner_events_.push(
            Event::RamImageDeclined{.why = Errc::bad_format},
            Event::Head{ERR_SITE(), {}, head.tag}
        );
        return;
    }

    negotiated_.hold_ram_image(req.recipe);
}

void SessionOwner::on(const UiRequest::MglOptions& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    negotiated_.hold_mgl_options(req);
}

void SessionOwner::on(const UiRequest::MountImage& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    MountAsk ask{UiRequest::MountImage::kKind, req.index, req.path, head.tag};
    if (req.shown_word)
        ask.shown_word = req.shown_word->byte;
    mounts_.on_mount_image(*this, ask);
}

void SessionOwner::on(const UiRequest::UnmountImage& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    if (req.row == proto::FileRowKind::File)
        return unload_row_(req.index, head.tag);
    mounts_.on_mount_image(
        *this,
        MountAsk{UiRequest::UnmountImage::kKind, req.index, PathText{}, head.tag}
    );
}

void SessionOwner::on(const UiRequest::SetNicLink& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    if (!ladder_host_.relink_nic(req.link))
        publish_refusal(UiRequest::SetNicLink::kKind, Errc::would_block, head.tag);
}

void SessionOwner::on(const UiRequest::SetUart& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    UartView view = uart_view_.sample().value;
    if (!view.binding.capable())
        return publish_refusal(UiRequest::SetUart::kKind, Errc::not_found, head.tag);
    const UartBinding next = view.binding
                                 .edited(req.pair, req.picks, BindTail::usb_serial_present());
    if (!bind_.rebind_uart(next, req.apply))
        return publish_refusal(UiRequest::SetUart::kKind, Errc::would_block, head.tag);
    view.binding = next;
    uart_view_.publish(view);
}

void SessionOwner::on(const UiRequest::SetIniKey& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    const bool was_on = cells_.ini.autosave.sample().value.enabled;
    (void)settings_.on(req, head);
    live_.after_write();
    route_stdout_(ini_.saved_stdout_sink());
    const bool now_on = cells_.ini.autosave.sample().value.enabled;
    if (was_on && !now_on)
        director_.release_holds();
}

void SessionOwner::on(const UiRequest::Rescue& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    live_.on(req, head);
    reload_if_owed_();
}

void SessionOwner::route_stdout_(StdoutRouter::Sink sink) {
    if (!stdout_armed_)
        return;
    if (const auto routed = stdout_router_.route(sink); !routed) {
        owner_events_.push(
            Event::SessionAdvisory{.why = routed.error().code},
            Event::Head{ERR_SITE(), {}, kUncaused}
        );
    }
}

void SessionOwner::reload_if_owed_() {
    if (!live_.take_reload_owed())
        return;

    if (!negotiated_.core_live())
        return;
    if (switch_.on_load_core(launcher_.alias(switch_.pending()), kUncaused, *this))
        minted_(phase::Stimulus::LoadCore);
}

void SessionOwner::answer_host_edit_(Event::HostEdited edited, CorrelationTag tag) noexcept {
    switch (edited.verdict) {
        case HostEditVerdict::Written:
            tally_.host_edits_written.add();
            break;
        case HostEditVerdict::Unchanged:
            tally_.host_edits_unchanged.add();
            break;
        case HostEditVerdict::RefusedAbsent:
            tally_.host_edits_refused_absent.add();
            break;
        case HostEditVerdict::RefusedValue:
            tally_.host_edits_refused_value.add();
            break;
        case HostEditVerdict::WriteFailed:
        case HostEditVerdict::kCount:
            tally_.host_edits_write_failed.add();
            break;
    }
    owner_events_.push(edited, Event::Head{ERR_SITE(), {}, tag});
}

SaveStageDirector::Facts SessionOwner::save_facts_() const noexcept {
    const bool declared = negotiated_.core_live()
        && cores::find_save_probe(negotiated_.core_name().view());
    std::optional<SaveStageDirector::Facts::ProbeFacts> probe{};
    if (const auto& row = negotiated_.save_probe()) {
        proto::OsdMask mask{};
        if (const OsdMaskCell::Sample s = osd_mask_cell_.sample())
            mask = s.value;
        bool menu_focus = false;
        if (const MenuFocusCell::Sample s = menu_focus_cell_.sample())
            menu_focus = s.value;
        probe = SaveStageDirector::Facts::ProbeFacts{
            .conf_gen = negotiated_.conf_scope().gen,
            .edge = row->trigger.edge(),
            .usable = negotiated_.save_probe_usable(mask),
            .menu_focus = menu_focus
        };
    }
    return SaveStageDirector::Facts{
        .enabled = cells_.ini.autosave.sample().value.enabled,
        .declared = declared,
        .probe = probe
    };
}

std::optional<SessionOwner::ResetBar> SessionOwner::reset_bar_(CoreScope scope) const noexcept {
    if (reboot_.owed() || switch_.switch_standing())
        return ResetBar::Switch;
    if (!negotiated_.core_live() || !negotiated_.conf_str())
        return ResetBar::NoCore;
    if (!negotiated_.in_scope(scope))
        return ResetBar::Stale;

    if (belt_.any_live(kLoadBelt)
        || mounts_.save_holds_load()
        || per_start_.run.has_value()
        || machine_.landing())
        return ResetBar::Loading;
    if (ladder_.live() || mounts_.save_mount_live() || per_start_.reset_owed.has_value())
        return ResetBar::Busy;
    return std::nullopt;
}

void SessionOwner::order_probe_(const proto::ResetEdge& edge) {
    const auto refuse = [this] {
        tally_.autosave_probe_refusals.add();
    };
    if (reset_bar_(negotiated_.conf_scope()))
        return refuse();
    if (const auto row = cores::find_core(negotiated_.core_name().view())) {
        const cores::ResetRow& reset = row->profile.reset;
        if (reset.ejects(edge) || (reset.ladders && reset.reacts(edge)))
            return refuse();
        if (row->saves_by_channel())
            return refuse();
    }
    if (!director_.open_window())
        return refuse();
    if (!ladder_host_.order(proto::LinkOp::CoreReset{.edge = edge})) {
        director_.cancel_window();
        return refuse();
    }
    tally_.autosave_probes_ordered.add();
}

void SessionOwner::on(const UiRequest::SwitchIni& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    if (!ini_.catalog().has(req.ini)) {
        tally_.ini_switch_absent.add();
        publish_refusal(UiRequest::SwitchIni::kKind, Errc::not_found, head.tag);
        return;
    }
    if (!handoff_ || !handoff_->write_altcfg(svc::handoff_byte_of(req.ini))) {
        publish_refusal(UiRequest::SwitchIni::kKind, Errc::io, head.tag);
        return;
    }
    if (switch_.on_load_core(launcher_.alias(switch_.pending()), head.tag, *this))
        minted_(phase::Stimulus::LoadCore);
}

void SessionOwner::on(const UiRequest::SdramDetected& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    const hal::SdramCfg measured = sdram_cfg_of(sdram_size_code(req.osd_mask));

    if (handoff_ && !handoff_->write_sdram_cfg(measured))
        tally_.sdram_write_failures.add();
    set_boot_cookie(proto::MemSizeCookie::of(measured));
}

void SessionOwner::set_boot_cookie(proto::MemSizeCookie c) {
    cookie_ = c;
    publish_fabric_();
}

void SessionOwner::note_memsz_(const UiRequest::LoadCore& req) noexcept {
    if (req.path.empty() || names_front_end_image(req.path.view(), req.xml))
        return;
    if (!cookie_.is_measured())
        tally_.memsz_unmeasured.add();
}

static_assert(UiRequestSink<SessionOwner>);

bool SessionOwner::retry_sdram_(const proto::ResetEdge& edge, CorrelationTag tag) {
    if (edge != proto::ResetEdge::user_button())
        return false;
    if (!ladder_host_.key_held(svc::EvdevCode{KEY_LEFTMETA})
        || !ladder_host_.key_held(svc::EvdevCode{KEY_LEFTSHIFT}))
        return false;
    const hal::SdramCfg trial = next_sdram_phase(cookie_);
    if (handoff_ && !handoff_->write_sdram_cfg(trial))
        tally_.sdram_write_failures.add();
    set_boot_cookie(proto::MemSizeCookie::of(trial));
    if (switch_.on_load_core(launcher_.alias(switch_.pending()), tag, *this))
        minted_(phase::Stimulus::LoadCore);
    return true;
}

void SessionOwner::on(const UiRequest::ResetCore& req, const UiRequest::Head& head) {
    constexpr UiRequest::Kind kKind = UiRequest::ResetCore::kKind;
    if (const std::optional<ResetBar> bar = reset_bar_(req.scope)) {
        switch (*bar) {
            case ResetBar::Switch:
                if (!switch_.refuse_in_switch(kKind, head.tag))
                    publish_refusal(kKind, Errc::negotiation, head.tag);
                return;
            case ResetBar::NoCore:
                return publish_refusal(kKind, Errc::core_load, head.tag);
            case ResetBar::Stale:
                return publish_refusal(kKind, Errc::stale, head.tag);
            case ResetBar::Loading:
                return refuse_busy(kKind, head.tag);
            case ResetBar::Busy:
                return publish_refusal(kKind, Errc::would_block, head.tag);
        }
    }
    if (retry_sdram_(req.edge, head.tag))
        return;
    const auto row = cores::find_core(negotiated_.core_name().view());
    const bool ejects = row && row->profile.reset.ejects(req.edge);
    const bool restarts_serial = negotiated_.named_profile().reset.restarts_serial(req.edge);

    if (ejects && content_tx_live())
        return refuse_busy(kKind, head.tag);

    if (req.select.field.valid() && !ladder_host_.order(infra::make<proto::LinkOp>(req.select))) {
        publish_refusal(kKind, Errc::would_block, head.tag);
        return;
    }

    const bool clears = req.edge.toggles_reset_bit();
    const proto::LinkOp::CoreReset op{.edge = req.edge};
    if (ejects) {
        const bool carried = ladder_.noreset();
        if (clears)
            ladder_.clear_noreset();
        mounts_.arm_mount(
            *this,
            MountAsk{
                UiRequest::Kind::UnmountImage,
                row->profile.staging.disc_slot,
                PathText{},
                head.tag
            }
        );
        if (!ladder_.live()) {
            ladder_.restore_noreset(carried);
            return;
        }
        per_start_.reset_owed = op;
        per_start_.serial_restart_owed = restarts_serial;
        return;
    }

    if (row && row->profile.reset.ladders && row->profile.reset.reacts(req.edge)) {
        if (!ladder_.arm_core(
                req.edge,
                {},
                *row,
                ladder_host_,
                ContentOwed{kKind, head.tag},
                negotiated_.folders()
            )) {
            publish_refusal(kKind, Errc::core_load, head.tag);
            return;
        }
        per_start_.serial_restart_owed = restarts_serial;

        rtc_.restart();
        return;
    }

    if (machine_.present() && clears)
        reset_machine_();
    if (!order_reset_(op, head.tag))
        return;
    if (clears)
        ladder_.clear_noreset();
    if (restarts_serial)
        restart_serial_();
}

void SessionOwner::restart_serial_() {
    const UartBinding running = uart_view_.sample().value.binding;
    if (!running.capable() || running.live().mode == UartMode::None)
        return;
    (void)bind_.rebind_uart(running, UiRequest::UartApply::Restart);
}

bool SessionOwner::order_reset_(const proto::LinkOp::CoreReset& op, CorrelationTag tag) noexcept {
    if (!ladder_host_.order(op)) {
        publish_refusal(UiRequest::ResetCore::kKind, Errc::would_block, tag);
        return false;
    }
    director_.restart_clock();
    tally_.resets_ordered.add();
    return true;
}

void SessionOwner::on(const UiRequest::Reboot& req, const UiRequest::Head& head) {
    if (!admit_(req, head.tag))
        return;
    reboot_.settle(true);
    phase_edge_(phase::Stimulus::Reboot);
}

void SessionOwner::misrouted(const UiRequest&) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    tally_.ui_request_misrouted.add();
}

bool SessionOwner::refuse_in_load_(UiRequest::Kind kind, CorrelationTag tag) noexcept {
    const bool rom_waits = mounts_.save_holds_load();
    const bool start_files = per_start_.run.has_value() || sidecars_.live();
    const bool landing = machine_.landing().has_value();
    if (!belt_.any_live(kLoadBelt) && !rom_waits && !start_files && !landing)
        return false;
    refuse_busy(kind, tag);
    return true;
}

void SessionOwner::refuse_busy(UiRequest::Kind asked, CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    tally_.loads_refused_busy.add();
    publish_refusal(asked, Errc::would_block, tag);
}

void SessionOwner::watch_start_() noexcept {

    const auto due = phase_.bound();
    if (start_bound_ == std::chrono::milliseconds::zero() || !due || !due->expired(clock_))
        return;
    if (rebooting_()) {
        phase_.end_bound();
        return refuse_rebooting_(phase::Stimulus::BoundExpired);
    }
    give_up_start_(Errc::timeout, phase::Stimulus::BoundExpired);
}

void SessionOwner::refresh_clock_() noexcept {

    if (!negotiated_.core_live() || ladder_.live() || download_lane_.unplayed())
        return;
    const auto op = rtc_.due(std::chrono::system_clock::now());
    if (op && push_dropping(inbox_, tally_, *op))
        rtc_.sent();
}

void SessionOwner::watch_bridge_() noexcept {

    if (switch_.switch_standing()
        || phase_.is(phase::PhaseKind::Recovering)
        || rebooting_()
        || phase_.in_stage<phase::Refused>() != nullptr)
        return;

    if (builder_.bridge_refused() || fate_.lane_stalled || ladder_host_.payload_stalled())
        end_bridge_session_();
}

void SessionOwner::watch_session_fate_() noexcept {
    const std::optional<SessionLevel> level = fate_reader_.take_if_changed(session_level_cell_);
    if (!level)
        return;
    const bool newly_failed = level->failed() && !fate_.failed();
    fate_ = *level;
    if (!newly_failed || before_seats_ || rebooting_())
        return;
    if (level->ever_ran) {
        reboot_.settle(true);
        phase_edge_(phase::Stimulus::Reboot);
        return;
    }
    tally_.failed_before_run.add();
}

void SessionOwner::end_bridge_session_() noexcept {
    owner_events_.push(
        Event::SessionFailed{.why = Errc::bridge_state},
        Event::Head{ERR_SITE(), {}, switch_.pending_tag()}
    );

    const bool start_open = phase_.is(phase::PhaseKind::Tail);
    if (start_open)
        abort_start_(Errc::bridge_state);

    phase::Facts f = facts_of(switch_, negotiated_, reboot_, Errc::bridge_state);
    f.front_end = owe_front_end_always_(switch_.pending());
    f.by_bridge = !start_open;
    judge_(phase_.take(phase::Stimulus::BridgeEnded, f), phase::Stimulus::BridgeEnded);
}

void SessionOwner::give_up_start_(Errc why, phase::Stimulus on) noexcept {

    if (why == Errc::timeout) {
        tally_.fallbacks.start_timeouts.add();
        tally_.crossed.fallbacks.publish(tally_.fallbacks);
    }
    refuse_started_switch_(why, on);
}

bool SessionOwner::owe_front_end_(const UiRequest::LoadCore& pending) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    if (front_end_armed_)
        return true;
    if (names_front_end_image(pending.path.view(), pending.xml)) {
        tally_.fallbacks.front_end_failed.add();
        tally_.crossed.fallbacks.publish(tally_.fallbacks);
    }
    return false;
}

bool SessionOwner::owe_front_end_always_(const UiRequest::LoadCore& pending) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    if (!names_front_end_image(pending.path.view(), pending.xml))
        return true;
    tally_.fallbacks.front_end_failed.add();
    tally_.crossed.fallbacks.publish(tally_.fallbacks);
    return false;
}

void SessionOwner::fall_back_to_front_end_() {
    if (!phase_.front_end_owed()
        || before_seats_
        || switch_.switch_standing()
        || readiness_.recovering())
        return;
    if (reboot_.failed()) {
        phase_.drop_front_end();
        return refuse_rebooting_(phase::Stimulus::FrontEnd);
    }

    if (!switch_.teardown_fits(*this))
        return;
    const UiRequest::LoadCore req{.path = front_end_image_, .xml = XmlKind::Rbf};
    const CoreSwitch::Asked asked = switch_.ask(req, kUncaused, *this);
    switch (asked) {
        case CoreSwitch::Asked::Yes:
            minted_(phase::Stimulus::FrontEnd);
            tally_.fallbacks.front_end_asked.add();
            break;
        case CoreSwitch::Asked::Invalid:
            phase_.drop_front_end();
            tally_.fallbacks.front_end_failed.add();
            break;
        case CoreSwitch::Asked::NoRoom:
            return;
    }
    tally_.crossed.fallbacks.publish(tally_.fallbacks);
}

void SessionOwner::publish_fabric_() {
    FabricState st{};
    st.gen = fabric_gen_;
    st.cookie = cookie_;
    st.configured = programmer_.programmed();
    st.bridges_down = programmer_.bridges_down();
    st.load_ok = readiness_.load_ok();
    cell_.publish(st);
}

namespace {

constexpr std::size_t kBootOrders = 4;
static_assert(proto::kLinkTxCapacity >= kBootOrders);

[[noreturn]] void refuse_boot_order(const char* what) noexcept {
    fatal(Error{Errc::would_block, ERR_SITE(), 0}, what);
}

}

void SessionOwner::start_boot(const BootStart& start) {
    if (!start.offers_bootcore)
        bootcore_.decline_offer();
    boot_companion_ = PathText{};
    if (svc::asset_name::extension_matches(start.companion, "MRA")) {
        (void)boot_companion_.assign(start.companion);
    }
    if (!start.load) {

        if (link_stands_by_())
            return end_boot_unlinked_();
        switch_.latch_pending(UiRequest::LoadCore{}, kUncaused);
        switch_.latch_step_arg(CoreSwitch::StepArg{.loaded = true});
        front_end_armed_ = true;
        before_seats_ = true;
        phase_edge_(phase::Stimulus::BootAdopt);
        return;
    }
    const UiRequest::LoadCore& req = *start.load;

    publish_fabric_();
    note_memsz_(req);
    switch_.latch_pending(req, kUncaused);
    phase_edge_(phase::Stimulus::BootLoad);

    front_end_armed_ = !req.path.empty() && !names_front_end_image(req.path.view(), req.xml);
    before_seats_ = true;
    if (!link_stands_by_()) {
        order_hold_reset_();
        if (!order_bind_decoders_(proto::BindGeneration{kBootGen}))
            refuse_boot_order("BOOT ORDER: the ring refused BindDecoders(PreSession)");
    }

    const CoreSwitch::StepArg arg = switch_.step_arg(switch_.program_at_boot(*this));
    switch_.latch_step_arg(arg);

    LendAnswer lend{};
    if (arg.loaded && link_stands_by_())
        lend = rearm_link_(proto::BindGeneration{kBootGen});
    if (lend.kind == LendAnswer::Kind::Pending) {
        lend_wait_ = LendWait{
            .gen = proto::BindGeneration{kBootGen},
            .bound = os::Deadline::in(clock_, kLendWaitBound),
            .barrier = std::nullopt,
            .arg = arg
        };
        return;
    }
    finish_boot_start_(arg, lend);
}

void SessionOwner::finish_boot_start_(const CoreSwitch::StepArg& arg, LendAnswer lend) {
    const bool lent = lend.kind == LendAnswer::Kind::Lent && arg.loaded && link_stands_by_();
    if (lend.kind == LendAnswer::Kind::Refused) {
        phase_edge_(phase::Stimulus::ProgramUnlinked);
        end_boot_unlinked_(lend.why);
        publish_fabric_();
        return;
    }

    if (lent) {
        order_hold_reset_();
        if (!order_bind_decoders_(proto::BindGeneration{kBootGen}))
            refuse_boot_order("BOOT ORDER: the ring refused BindDecoders(PreSession)");
    }
    if (!order_refusable_(
            proto::LinkOp::ApplyCore{.loaded = arg.loaded, .gen = proto::BindGeneration{kBootGen}}
        ))
        refuse_boot_order("BOOT ORDER: the ring refused ApplyCore");
    phase_edge_(phase::Stimulus::BootApply);
    if (negotiated_.facts_pending()) {
        bind_.facts(negotiated_.pending_facts());
        negotiated_.facts_sent();
    }

    publish_fabric_();
}

void SessionOwner::refuse_file_ask(UiRequest::Kind asked, CorrelationTag tag, Errc code) noexcept {
    TASTY_SEAT_BODY(SessionOwner);

    publish_refusal(asked, code, tag);
    tally_.files_failed.add();
}

void SessionOwner::finish_pick_(UiRequest::Kind asked, CorrelationTag tag, ContentPick::Out&& out) {
    offer_(std::move(out.orders));
    if (out.busy)
        return refuse_busy(asked, tag);
    if (out.refuse)
        return refuse_file_ask(asked, tag, *out.refuse);
    if (out.run)
        run_load_(*out.run);
}

void SessionOwner::run_load_(const PickedLoad& load) {
    if (const auto gen = attach_row_savestates(load.opensave, load.content.path.view())) {
        hold_for_savestates(load, *gen, os::Deadline::in(clock_, cores::kSaveStateHoldBound));
        return;
    }
    run_attached_(load);
}

void SessionOwner::run_attached_(const PickedLoad& load) {
    const infra::Tally failed = tally_.files_failed;
    const infra::Tally drops = tally_.op_drops;
    const infra::Tally busy = tally_.loads_refused_busy;
    ContentPick::After after = content_.run_attached_load(load, per_start_.loading.phase(), *this);
    const bool shaped = after.orders.pieces.has_value();
    after_content_(std::move(after));
    if (answer_choice_(load.content.asked, load.content.tag))
        return;
    if (tally_.files_failed != failed || tally_.op_drops != drops)
        return;
    if (tally_.loads_refused_busy != busy)
        return;
    if (machine_.present() && (shaped || content_.content_watched())) {
        machine_.land_later(
            {.index = load.content.slot,
             .choice = load.content.choice,
             .path = load.content.path,
             .source = load.source}
        );

        if (shaped)
            belt_.gate(
                {.key = machine_.opening(load.content.slot),
                 .due = os::Deadline::in(clock_, LoadBelt::kServantSettleBound)}
            );
        machine_.step(inbox_);
        if (shaped)
            return;
    }
    hold_slot_(
        proto::FileRowId::file(load.content.slot.io()),
        load.source,
        load.content.path.view()
    );
}

void SessionOwner::step_savestate_hold_() {
    const auto hold = belt_.savestate_hold();
    if (!hold)
        return;
    if (!savestates_answered_(hold->gen)) {
        if (!hold->due.expired(clock_))
            return;
        tally_.savestate_hold_expiries.add();
    }
    const PickedLoad load = belt_.take_savestate_hold()->load;
    run_attached_(load);
}

bool SessionOwner::content_ordered_() const noexcept {
    const bool rom_waits = mounts_.save_holds_load();
    return !content_.picked_load() && !belt_.any_live(kContentOwing) && !rom_waits;
}

std::optional<proto::ActKey> SessionOwner::attach_row_savestates(
    bool opensave,
    std::string_view rom
) {
    TASTY_SEAT_BODY(SessionOwner);
    const auto& conf = negotiated_.conf_str();
    if (!opensave || !conf || !conf->savestate().has_value())
        return std::nullopt;
    const proto::ActKey gen = ladder_host_.next_act();
    if (!ladder_host_.order_savestates(rom, gen))
        return std::nullopt;
    return gen;
}

void SessionOwner::hold_for_savestates(
    const PickedLoad& load,
    proto::ActKey gen,
    os::Deadline due
) {
    TASTY_SEAT_BODY(SessionOwner);
    belt_.hold(LoadBelt::SaveStateHold{.load = load, .gen = gen, .due = due});
}

bool SessionOwner::savestates_answered_(proto::ActKey gen) const noexcept {
    return save_state_facts_.sample().value.answered.at_or_past(gen);
}

bool SessionOwner::arm_open_save(
    const ContentRequest& cr,
    UiRequest::SaveChoice choice,
    CorrelationTag tag
) {
    TASTY_SEAT_BODY(SessionOwner);
    const auto core = cores::find_core(negotiated_.core_name().view());
    if (core && core->profile.staging.staged && !core->profile.staging.rows_open_save)
        return false;
    if (mounts_.save_mount_live() || mounts_.mount_held() || ladder_.live()) {
        tally_.open_saves_skipped.add();
        return false;
    }
    auto path = open_save_path_(cr.path.view(), choice);
    if (!path) {
        tally_.open_saves_skipped.add();
        return false;
    }
    mounts_.arm_load_save(
        MountAsk{
            .which = UiRequest::Kind::LoadFile,
            .index = proto::IoIndex{0},
            .path = *path,
            .tag = tag
        },
        cr
    );
    tally_.open_saves_armed.add();
    return true;
}

std::optional<PathText> SessionOwner::open_save_path_(
    std::string_view rom,
    UiRequest::SaveChoice choice
) {
    const auto& core_name = negotiated_.core_name();
    if (core_name.empty())
        return std::nullopt;
    const std::string leaf = std::string(infra::stem(rom)) + ".sav";
    std::string path;
    if (choice == UiRequest::SaveChoice::User) {
        const cores::CoreFolders& folders = negotiated_.folders();
        const std::string dir = svc::card_rel({svc::kSavesDir, folders.save.view()});
        if (!card_.ensure_dir(dir))
            return std::nullopt;
        cores::SavePlaces at{.stock = svc::card_rel({dir, leaf}), .former = {}};
        if (!folders.former.empty())
            at.former = svc::card_rel({svc::kSavesDir, folders.former.view(), leaf});
        path = cores::save_to_mount(std::move(at), vfs_, card_);
    } else {
        if (replay_save_root_.empty())
            return std::nullopt;
        const std::string dir = svc::card_rel({replay_save_root_.view(), core_name.view()});
        if (!card_.ensure_dir(dir))
            return std::nullopt;
        path = svc::card_rel({dir, leaf});
        if (!prime_replay_save_(path, choice == UiRequest::SaveChoice::ReplaySeeded))
            return std::nullopt;
    }
    PathText out{};
    if (!out.assign(path))
        return std::nullopt;
    return out;
}

bool SessionOwner::prime_replay_save_(std::string_view path, bool seeded) {
    std::vector<std::uint8_t> seed;
    if (seeded) {
        std::string from(replay_save_root_.view());
        from += '/';
        from.append(kReplaySeedName);

        auto bytes = read_file(vfs_, from);
        if (!bytes)
            return false;
        seed = std::move(*bytes);
    }
    return card_.replace_file(path, std::as_bytes(std::span<const std::uint8_t>(seed))).has_value();
}

bool SessionOwner::rung_pending() const noexcept {
    return rung_wait_() == Wait::Now;
}

bool SessionOwner::scanout_unread() const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    return programmer_.scanout_unread();
}

SessionOwner::Wait SessionOwner::rung_wait_() const noexcept {
    if (reboot_.owed())
        return Wait::None;
    return belt_.wait(*this);
}

proto::BindGeneration SessionOwner::conf_gen() const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    return negotiated_.conf_scope().gen;
}

void SessionOwner::step_held(RungSlot slot) {
    TASTY_SEAT_BODY(SessionOwner);
    switch (slot) {
        case RungSlot::BootLadder:

            if (per_start_.init_after_files && belt_.any_live(kLoadBelt))
                return;
            per_start_.init_after_files = false;
            step_ladder_();
            return;
        case RungSlot::SavestateHold:

            step_savestate_hold_();
            return;
        case RungSlot::SaveMount:
            mounts_.step_save_mount(*this);
            return;
        case RungSlot::AddonsAfter:

            if (belt_.addons_after_owed() && content_ordered_())
                belt_.promote_addons_after();
            return;
        case RungSlot::ServantGate:
            step_servant_gate_();
            return;
        case RungSlot::Watch:
            offer_(content_.step_watch());
            post_landing_();
            return;
        case RungSlot::Sidecars:
            sidecars_.step(ladder_host_, tally_);
            return;
        case RungSlot::StartChain:
            if (start_burst_due_())
                step_start_chain_();
            return;
        case RungSlot::Addons:
        case RungSlot::Pieces:
        case RungSlot::Load:
        case RungSlot::Manifest:
        case RungSlot::Walk:
        case RungSlot::Companion:
        case RungSlot::kCount:
            return;
    }
}

SessionOwner::Wait SessionOwner::held_wait(RungSlot slot) const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    const auto each = [](bool live, bool now) noexcept {
        return !live ? Wait::None : (now ? Wait::Now : Wait::Later);
    };
    const bool room = inbox_.ring().size() < proto::kLinkTxCapacity;
    switch (slot) {
        case RungSlot::BootLadder:
            if (per_start_.init_after_files && belt_.any_live(kLoadBelt))
                return each(ladder_.live(), false);
            return each(ladder_.live(), (ladder_.moved() || belt_.walk_answered()) && room);
        case RungSlot::SavestateHold: {
            const auto hold = belt_.savestate_hold();
            return each(hold.has_value(), hold && savestates_answered_(hold->gen));
        }
        case RungSlot::SaveMount:

            return each(mounts_.save_mount_live(), mounts_.mirror_filling());
        case RungSlot::AddonsAfter:
            return each(belt_.addons_after_owed(), content_ordered_());
        case RungSlot::ServantGate: {
            const auto gate = belt_.pieces_gate();
            const bool open = gate && (machine_.settled(gate->key) || gate->due.expired(clock_));
            return each(gate || machine_.owes(), open || (machine_.owes() && room));
        }
        case RungSlot::Watch:
            return each(
                content_.content_watched() || machine_.landing(),
                content_.watch_answered() && room
            );
        case RungSlot::Sidecars:
            return each(sidecars_.live(), sidecars_.wants_pass(inbox_));
        case RungSlot::StartChain:
            return each(per_start_.run.has_value(), start_burst_due_());
        case RungSlot::Addons:
        case RungSlot::Pieces:
        case RungSlot::Load:
        case RungSlot::Manifest:
        case RungSlot::Walk:
        case RungSlot::Companion:
        case RungSlot::kCount:
            break;
    }
    return Wait::None;
}

void SessionOwner::content_loaded() {
    TASTY_SEAT_BODY(SessionOwner);
    director_.restart_clock();
    publish_done(content_.content_owed().which, content_.content_owed().tag);
}

void SessionOwner::content_failed(Errc why) {
    TASTY_SEAT_BODY(SessionOwner);
    director_.restart_clock();
    const ContentOwed& owed = content_.content_owed();
    if (owed.tag != kUncaused)
        publish_refusal(owed.which, why, owed.tag);
    if (machine_.landing())
        end_landing_(false);
}

void SessionOwner::rest_ended() {
    TASTY_SEAT_BODY(SessionOwner);
    director_.restart_clock();
}

void SessionOwner::addons_closed() {
    TASTY_SEAT_BODY(SessionOwner);
    if (auto& picked = content_.picked_load()) {
        const PickedLoad load = *picked;
        picked.reset();
        run_load_(load);
    }
}

void SessionOwner::last_piece_sent(FileTxPieces& pieces) {
    TASTY_SEAT_BODY(SessionOwner);
    content_.watch_last_piece(pieces);

    if (pieces.companion_follows())
        follow_content_(pieces.path(), pieces.wire_index());
}

void SessionOwner::manifest_failed(Errc why) {
    TASTY_SEAT_BODY(SessionOwner);
    if (rebooting_())
        return refuse_rebooting_(phase::Stimulus::ManifestFailed);
    give_up_start_(why, phase::Stimulus::ManifestFailed);
}

void SessionOwner::manifest_done() {
    TASTY_SEAT_BODY(SessionOwner);
    finish_core_made_();
}

void SessionOwner::offer_(BeltOrders&& orders) {
    if (belt_.offer(std::move(orders)))
        return;
    (void)log_.push(LogRec::Refusal{Errc::busy, ERR_SITE()}, log_now_());
}

void SessionOwner::plan_walk_(const LadderHostAdapter::WalkAsk& walk) {
    TASTY_SEAT_BODY(SessionOwner);
    content_.content_owed() = ContentOwed{};
    belt_.refuse_walk(walk.gen);
    const auto row = cores::find_core(negotiated_.core_name().view());
    if (!row || !row->has_loader())
        return;
    const bool turbo = negotiated_.conf_str() && negotiated_.conf_str()->declares_turbo();
    auto loader = row->make_loader(
        cores::LoaderContext{
            vfs_,
            row->profile,
            turbo,
            content_.loader_memo(),
            aperture_,
            infra::OptRef<const proto::StatusCell>{status_cell_},
            negotiated_.folders()
        }
    );
    const cores::LoadAsk ask{
        .index = proto::WideIoIndex::of(walk.slot),
        .path = walk.path.view(),
        .disc = true
    };
    auto plan = loader->plan(ask, ladder_host_.status_word());
    auto w = plan ? LoadWalk::start(std::move(loader), std::move(*plan), row->profile.windows)
                  : Ex<LoadWalk>{std::unexpected(plan.error())};
    if (!w) {
        tally_.files_failed.add();
        return;
    }
    content_.forget_watch();
    belt_.offer(std::move(*w), walk.gen);
}

void SessionOwner::begin_companion(std::string_view path) {
    TASTY_SEAT_BODY(SessionOwner);
    if (!companion_.present())
        return;
    if (belt_.companion_walk()) {
        tally_.companion_skips.add();
        return;
    }
    auto w = companion_.plan(path);
    if (!w) {
        tally_.companion_skips.add();
        return;
    }
    content_.forget_watch();
    belt_.offer(std::move(*w));
    tally_.companion_walks.add();

    if (!belt_.companion_walk()->loads())
        step_companion_();
    if (belt_.companion_walk() && !belt_.companion_walk()->loads())
        step_companion_();
}

void SessionOwner::after_content_(ContentPick::After&& after) {
    offer_(std::move(after.orders));
    if (after.companion)
        follow_content_(after.companion->view(), after.slot);
    director_.restart_clock();
}

void SessionOwner::follow_content_(std::string_view path, proto::WideIoIndex index) {
    if (sidecars_.plan(path, index, vfs_)) {
        content_.forget_watch();
        sidecars_.step(ladder_host_, tally_);
    }
    begin_companion(path);
}

void SessionOwner::step_companion_() {
    belt_.step_companion(*this, ladder_host_);
}

void SessionOwner::bios_missing_() {

    owner_events_.push(
        Event::InfoRequest{.id = InfoId::CdBiosMissing},
        Event::Head{ERR_SITE(), {}, kUncaused}
    );
}

cores::ILadderHost& SessionOwner::ladder_host() noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    return ladder_host_;
}

bool SessionOwner::arm_loader(
    const ContentRequest& req,
    std::string_view save,
    proto::FileSize save_bytes
) {
    TASTY_SEAT_BODY(SessionOwner);
    ContentPick::Armed a = content_.arm_loader(req, save, save_bytes);
    offer_(std::move(a.orders));
    (void)answer_choice_(req.asked, req.tag);
    return a.taken;
}

void SessionOwner::perform_content(const ContentRequest& req) {
    TASTY_SEAT_BODY(SessionOwner);
    if (req.save.any())
        negotiated_.note_saved_content(req.path.view());
    after_content_(content_.perform_content(req, per_start_.loading.phase()));
}

void SessionOwner::launch_content(const ContentRequest& cr) {
    TASTY_SEAT_BODY(SessionOwner);
    after_content_(content_.launch_content(cr, per_start_.loading.phase()));
    (void)answer_choice_(cr.asked, cr.tag);
}

bool SessionOwner::content_tx_live() const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    if (per_start_.run)
        return true;
    if (per_start_.loading.loading())
        return false;
    return belt_.any_live(kPieceRun) || content_.content_watched();
}

void SessionOwner::reset_occupancy_(const proto::ConfStr& cs) {
    occupancy_.conf_gen = negotiated_.conf_scope().gen;
    occupancy_.slots.fill(std::nullopt);
    const RememberedStem& stem = negotiated_.remembered_stem();
    auto place = occupancy_.slots.begin();
    for (const proto::ConfStrEntry& e : cs.file_slots().rows()) {
        if (place == occupancy_.slots.end())
            break;
        const proto::FileRowId row = e.file_row();
        if (occupancy_.holding(row))
            continue;
        *place = SlotHolding{
            .row = row,
            .remembered = !stem.empty() && !read_remembered_path(vfs_, stem, row).empty()
        };
        ++place;
    }
    publish_occupancy_();
}

void SessionOwner::hold_slot_(proto::FileRowId row, SlotSource source, std::string_view path) {
    const infra::OptRef<const SlotHolding> held = occupancy_.holding(row);
    if (!held)
        return;
    SlotHolding next = *held;
    next.source = source;
    next.read_only = false;
    next.name.clear();
    if (source != SlotSource::Empty)
        (void)next.name.assign(infra::basename(path));
    const RememberedStem& stem = negotiated_.remembered_stem();
    next.remembered = !stem.empty() && !read_remembered_path(vfs_, stem, row).empty();
    occupancy_ = occupancy_.with(next);
    publish_occupancy_();
}

void SessionOwner::publish_occupancy_() noexcept {
    slot_occupancy_.publish(occupancy_);
}

void SessionOwner::stage_choice_(const UiRequest::LoadFile& req, CorrelationTag tag) noexcept {
    choice_ask_.asked = tag;
    choice_ask_.index = req.index;
    choice_ask_.item = req.item;
    choice_ask_.scope = req.scope;
    choice_ask_.path = req.path;
    choice_ask_.title.clear();
    choice_ask_.labels.fill({});
}

bool SessionOwner::answer_choice_(UiRequest::Kind asked, CorrelationTag tag) noexcept {
    const std::unique_ptr<cores::ILoader> refused = content_.take_choice_refusal();
    if (!refused)
        return false;
    const cores::LoadChoiceList list = refused->choices();
    if (tag != kUncaused && choice_ask_.asked == tag && !list.labels.empty()) {
        (void)choice_ask_.title.assign(list.title);
        choice_ask_.labels.fill({});
        auto into = choice_ask_.labels.begin();
        for (const std::string_view label : list.labels) {
            if (label.empty() || into == choice_ask_.labels.end())
                break;
            (void)into->assign(label);
            ++into;
        }
        load_choice_.publish(choice_ask_);
    }
    if (tag == kUncaused) {
        tally_.files_failed.add();
        return true;
    }
    refuse_file_ask(asked, tag, Errc::choice_needed);
    return true;
}

void SessionOwner::mount_settled(const MountAsk& ask, bool held) {
    TASTY_SEAT_BODY(SessionOwner);
    const proto::FileRowId row = proto::FileRowId::mount(ask.index);
    if (held) {
        hold_slot_(row, ask.source, ask.path.view());
    } else {
        hold_slot_(row, SlotSource::Empty, {});
    }
}

const cores::HostPolicy& SessionOwner::host_policy_() const noexcept {
    return negotiated_.loaded_profile().host;
}

bool SessionOwner::mount_on_servant(const MountAsk& ask) {
    TASTY_SEAT_BODY(SessionOwner);
    if (!machine_.present())
        return false;
    machine_.mounted(ask.index, ask.path);
    machine_.step(inbox_);
    return true;
}

void SessionOwner::reset_machine_() {
    machine_.order_reset();
    machine_.step(inbox_);
    content_.loader_memo().first_cart = {};
    const SlotOccupancy before = occupancy_;
    for (const std::optional<SlotHolding>& held : before.slots) {
        if (!held)
            break;
        const bool taken_out = held->row.kind == proto::FileRowKind::Mount
            || cores::unloads(host_policy_(), held->row.index);
        if (taken_out && held->source != SlotSource::Empty)
            hold_slot_(held->row, SlotSource::Empty, {});
    }
}

void SessionOwner::step_servant_gate_() {
    machine_.step(inbox_);
    const auto gate = belt_.pieces_gate();
    if (!gate)
        return;
    if (machine_.settled(gate->key)) {
        if (const auto& l = machine_.landing())
            hold_slot_(proto::FileRowId::file(l->index.io()), l->source, l->path.view());
        return belt_.open_gate();
    }
    if (!gate->due.expired(clock_))
        return;
    tally_.servant_gate_expiries.add();
    machine_.refuse_landing();
    machine_.step(inbox_);
    belt_.refuse_gated(*this);
}

void SessionOwner::post_landing_() {
    if (!machine_.landing())
        return;
    if (belt_.any_live(kLoaderBusy) || content_.content_watched())
        return;
    end_landing_(content_.last_served());
}

void SessionOwner::end_landing_(bool served) {
    const proto::IoIndex index = machine_.landing()->index.io();
    machine_.land(served);
    machine_.step(inbox_);
    if (!served)
        empty_bay_(index);
}

void SessionOwner::unload_row_(proto::IoIndex index, CorrelationTag tag) {
    constexpr UiRequest::Kind kKind = UiRequest::UnmountImage::kKind;
    if (!machine_.present() || !cores::unloads(host_policy_(), index))
        return publish_refusal(kKind, Errc::not_found, tag);
    machine_.unloaded(proto::WideIoIndex::of(index));
    machine_.step(inbox_);
    empty_bay_(index);
    publish_done(kKind, tag);
}

void SessionOwner::empty_bay_(proto::IoIndex index) {
    const std::span<const proto::IoIndex> bays = host_policy_().unload_rows;
    if (!bays.empty() && bays.front() == index)
        content_.loader_memo().first_cart = {};
    hold_slot_(proto::FileRowId::file(index), SlotSource::Empty, {});
}

void SessionOwner::step_ladder_() {
    (void)belt_.take_walk_answer();
    const OwnerLadder::Step step = ladder_.step();

    if (auto ask = ladder_host_.take_walk())
        plan_walk_(*ask);
    if (step.bios_missing)
        bios_missing_();
    if (step.ended)
        finish_ladder_(*step.ended);
}

void SessionOwner::finish_ladder_(const OwnerLadder::Ended& end) {
    mounts_.ladder_ended();
    director_.restart_clock();
    const Event::Head head{ERR_SITE(), {}, kUncaused};
    if (end.ok) {
        if (end.touched) {
            owner_events_.push(
                Event::SdActivity{.index = proto::WideIoIndex::of(end.index).fio_byte()},
                head
            );
        }
        publish_done(end.owed.which, end.owed.tag);
    } else {

        owner_events_.push(
            Event::InfoRequest{.id = InfoId::ImageMountFailed},
            Event::Head{ERR_SITE(), {}, end.owed.tag}
        );
        hold_slot_(proto::FileRowId::mount(end.index), SlotSource::Empty, {});
    }

    if (per_start_.reset_owed.has_value()) {
        const proto::LinkOp::CoreReset op = *per_start_.reset_owed;
        per_start_.reset_owed.reset();
        (void)order_reset_(op, kUncaused);
    }

    if (std::exchange(per_start_.serial_restart_owed, false))
        restart_serial_();
    if (per_start_.boot_restore == BootRestore::Laddered) {
        finish_boot_restore_();
        return;
    }
    mounts_.arm_next_mount(*this);
}

void SessionOwner::drop_ladder_() {
    rtc_.disarm();
    ladder_.drop();
    ladder_host_.drop_window();
    mounts_.drop();
    save_owners_.drop();
    machine_.drop();
    belt_.cancel();
    content_.drop_watch();
    content_.picked_load().reset();

    per_start_ = PerStart{};
    sidecars_.cancel();
    negotiated_.clear_core_name();
}

void SessionOwner::forget_core_() noexcept {
    belt_.drop_companion();
    companion_.withdraw();
    machine_.withdraw();
    sidecars_.withdraw();
    ladder_host_.close_share();
    negotiated_.forget();
}

std::string_view SessionOwner::make_core_rel_() const noexcept {
    const UiRequest::LoadCore& pending = switch_.pending();
    if (pending.xml == XmlKind::Mra && !pending.path.empty())
        return pending.path.view();
    return negotiated_.defmra_rel();
}

bool SessionOwner::build_has_manifest_(const proto::ConfStr& cs) const {
    TASTY_SEAT_BODY(SessionOwner);
    const UiRequest::LoadCore& pending = switch_.pending();
    if (pending.xml == XmlKind::Mra && !pending.path.empty())
        return true;
    return !negotiated_.defmra_elected(cs.default_manifest(), pending).empty()
        || !boot_companion_.view().empty();
}

void SessionOwner::order_make_core_(const MakeCoreFacts& facts, const svc::ConfigSnapshot& cfg) {
    belt_.drop_manifest();
    const std::string_view rel = make_core_rel_();

    const std::string built_from{rel.empty() ? boot_companion_.view() : rel};
    boot_companion_ = PathText{};
    negotiated_.note_build(built_from);
    ManifestRel manifest{.gen = negotiated_.conf_scope().gen};
    if (!manifest.rel.assign(built_from))
        manifest.rel.clear();
    manifest_.publish(manifest);
    const auto& conf = negotiated_.conf_str();
    proto::LinkOp::AdoptCore op = builder_.build(
        CoreBuilder::Ask{
            .name = negotiated_.core_name().view(),
            .manifest = {.path = built_from, .text = negotiated_.manifest_text()},
            .irqs = conf ? conf->irq_bindings() : std::span<const proto::IrqBinding>{},
            .lw = conf ? conf->lw_windows() : std::span<const proto::AxiLwDecl>{},
            .lw_presence = negotiated_.lw_presence(),
            .fabric = facts.fabric,
            .fabric_gen = fabric_gen_,
            .mount_slots = conf ? conf->mount_slot_mask() : proto::BlockSlotMask{},
            .terms = negotiated_.terms(),
            .translation = conf ? conf->pad_directive().translation : proto::JoyTranslation::None,
            .conf_gen = negotiated_.conf_scope().gen
        }
    );

    const cores::ManifestDocFacts doc = op.outcome == proto::LinkOp::Built::Core
            && !built_from.empty()
        ? build_doc_facts(vfs_, negotiated_.manifest_text(), built_from)
        : cores::ManifestDocFacts{};

    const IdentityRecord::Stamp stamp = identity_stamp_ = identity_stamp_.next();
    op.identity = stamp;
    const IdentityRecord::Inputs in{
        .identity_bound = facts.identity_bound,
        .fields = conf ? bind_identity_fields(*conf) : std::array<std::string_view, 4>{},
        .button_override = {doc.buttons_names, doc.buttons_default},
        .keyboard_first = conf && conf->pad_directive().keyboard_first,
        .gamepad_defaults = cfg.gamepad_defaults(),
        .log_file_entry = cfg.log_file_entry(),
        .stamp = stamp
    };
    identity_record_cell_.publish(build_identity_record(in, negotiated_.pending_facts()));

    if (!push_gating(inbox_, tally_, ops_.sleeper, infra::make<proto::LinkOp>(op))) {
        builder_.forget(op);
        give_up_start_(Errc::would_block, phase::Stimulus::MakeRefused);
        return;
    }

    if (negotiated_.made_with_manifest() && conf && conf->savestate().has_value()) {
        (void)ladder_host_.order_savestates(
            negotiated_.manifest_rel().view(),
            ladder_host_.next_act()
        );
    }

    phase_.rebound(os::Deadline::in(clock_, start_bound_));
}

void SessionOwner::order_hold_reset_() noexcept {
    order_(proto::LinkOp::HoldReset{});
}

template <class A>
void SessionOwner::order_(const A& alt) noexcept {
    (void)push_dropping(inbox_, tally_, alt);
}

template <class A>
bool SessionOwner::order_refusable_(const A& alt) noexcept {
    return push_refusing(inbox_, tally_, alt);
}

bool SessionOwner::order_bind_decoders_(proto::BindGeneration gen) noexcept {
    return order_refusable_(
        proto::LinkOp::BindDecoders{.table = proto::LinkOp::DecoderTable::PreSession, .gen = gen}
    );
}

void SessionOwner::order_census_bind_(proto::BindGeneration gen) noexcept {
    (void)order_refusable_(
        proto::LinkOp::BindDecoders{.table = proto::LinkOp::DecoderTable::Census, .gen = gen}
    );
}

bool SessionOwner::owes_switch_(proto::BindGeneration gen) const noexcept {
    return gen == switch_.bind_generation();
}

void SessionOwner::publish_done(UiRequest::Kind which, CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    if (tag == kUncaused)
        return;
    owner_events_.push(Event::RequestDone{.which = which}, Event::Head{ERR_SITE(), {}, tag});
}

void SessionOwner::publish_refusal(UiRequest::Kind which, Errc code, CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    owner_events_.push(
        Event::RequestRefused{.which = which, .why = code},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

void SessionOwner::abort_start_(Errc why) noexcept {

    if (link_lender_ && granted_ == switch_.bind_generation()) {
        link_lender_->withdraw();
        granted_.reset();
    }
    switch_.end(proto::LinkOp::AbortSwitch{.why = why, .gen = switch_.bind_generation()});

    per_start_.loading = CoreLoading{};

    if (std::exchange(per_start_.boot_restore, BootRestore::None) == BootRestore::Laddered) {
        ladder_.drop();
        ladder_host_.drop_window();
    }
    order_census_bind_(switch_.bind_generation());
}

void SessionOwner::refuse_started_switch_(Errc why, phase::Stimulus on) noexcept {

    owner_events_.push(
        Event::SessionFailed{.why = why},
        Event::Head{ERR_SITE(), {}, switch_.pending_tag()}
    );
    abort_start_(why);

    phase::Facts f = facts_of(switch_, negotiated_, reboot_, why);
    f.front_end = owe_front_end_(switch_.pending());
    judge_(phase_.take(on, f), on);
}

void SessionOwner::load_core_config_(cores::ConfigSlot slot, CorrelationTag tag) {
    const auto row = cores::find_core(negotiated_.core_name().view());
    const bool boots = row && row->profile.reset.restore_boots;

    if (boots && ladder_.live()) {
        publish_refusal(UiRequest::Kind::LoadCoreConfig, Errc::would_block, tag);
        return;
    }
    switch (saves_.load_slot(slot, tag)) {
        case SlotLoad::NoRole:
            publish_refusal(UiRequest::Kind::LoadCoreConfig, Errc::not_found, tag);
            return;
        case SlotLoad::Refused:
            return;
        case SlotLoad::Bound:
            break;
    }

    saves_.publish_slot_previews();
    if (boots && !arm_restore_ladder_(saves_.slot_rel(slot))) {
        publish_refusal(UiRequest::Kind::LoadCoreConfig, Errc::would_block, tag);
    }
}

bool SessionOwner::arm_restore_ladder_(std::string_view config) {
    const auto row = cores::find_core(negotiated_.core_name().view());
    if (!row)
        return false;
    return ladder_
        .arm_core(std::nullopt, config, *row, ladder_host_, ContentOwed{}, negotiated_.folders());
}

void SessionOwner::finish_boot_restore_() noexcept {
    per_start_.boot_restore = BootRestore::None;
    order_session_up_();
}

void SessionOwner::on(const proto::LinkEvent::SaveBytes& e) {
    if (e.status == proto::SaveStatus::Nothing)
        return;
    saves_.on_save_bytes(e);
}

void SessionOwner::on(const proto::LinkEvent::ReadyEdge&) noexcept {
    tally_.link_event_unhandled.add();
}

void SessionOwner::on(const proto::LinkEvent::BlockRequest&) noexcept {
    tally_.link_event_unhandled.add();
}

void SessionOwner::on(const proto::LinkEvent::StartRefused& e) noexcept {

    if (!owes_switch_(e.bind_gen)) {
        tally_.stale_events.add();
        return;
    }
    if (rebooting_())
        return refuse_rebooting_(phase::Stimulus::StartRefused);
    if (const auto* refused = phase_.in_stage<phase::Refused>()) {

        if (refused->by_bridge && refused->gen == switch_.bind_generation()) {
            abort_start_(e.err);
            return;
        }
        tally_.stale_events.add();
        return;
    }
    refuse_started_switch_(e.err, phase::Stimulus::StartRefused);
}

void SessionOwner::on(const proto::LinkEvent::PolledWord& w) noexcept {
    if (w.shape != proto::user_io::PollShape::ChangeCounter) {
        tally_.link_event_misrouted.add();
        return;
    }
    cmos_.on_change_count(w.word);
}

void SessionOwner::upkeep_() {
    if (switch_.switch_standing() || ladder_.live() || !negotiated_.core_live())
        return;
    const std::chrono::milliseconds hold = negotiated_.loaded_profile().reset.reload_hold;
    if (hold > std::chrono::milliseconds::zero()) {
        hal::PinLevels levels{};
        const bool sampled = pin_levels_.sample_into(levels) != 0u;

        bool menu_focus = false;
        if (const MenuFocusCell::Sample s = menu_focus_cell_.sample())
            menu_focus = s.value;
        const bool down = sampled && levels.user_button && !menu_focus;
        if (reload_hold_.sample(down, hold, clock_.now())) {
            const auto row = cores::find_core(negotiated_.core_name().view());
            if (row
                && ladder_.arm_core(
                    proto::ResetEdge::user_button(),
                    {},
                    *row,
                    ladder_host_,
                    ContentOwed{},
                    negotiated_.folders()
                )) {
                return;
            }
        }
    }
    cmos_.tick(ladder_host_);
}

void SessionOwner::misrouted(const proto::LinkEvent&) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    tally_.link_event_misrouted.add();
}

static_assert(LinkEventMainSink<SessionOwner>);

void SessionOwner::on(const proto::LinkEvent::CoreMade& m) noexcept {
    if (!owes_switch_(m.bind_gen)) {
        tally_.stale_events.add();
        return;
    }
    if (rebooting_())
        return refuse_rebooting_(m.made ? phase::Stimulus::CoreMade : phase::Stimulus::CoreRefused);
    if (phase_.in_stage<phase::Refused>() != nullptr) {
        tally_.stale_events.add();
        return;
    }
    phase_.end_bound();
    per_start_.boot_restore = BootRestore::None;
    negotiated_.note_made(m.made);
    if (m.made) {
        belt_.drop_companion();
        machine_.withdraw();
        companion_.make();
        machine_.make();
        sidecars_.make(negotiated_);
    }
    if (!m.made) {

        tally_.core_make_refusals.add();
        refuse_started_switch_(m.err, phase::Stimulus::CoreRefused);
        return;
    }

    per_start_.made = MadeFacts{
        .restore_owed = m.restore_owed,
        .cheat_records = negotiated_.made_with_manifest()
    };
    phase_edge_(phase::Stimulus::CoreMade);

    if (arm_manifest_())
        return;
    finish_core_made_();
}

bool SessionOwner::arm_manifest_() {
    belt_.drop_manifest();
    if (!negotiated_.made_with_manifest())
        return false;
    const auto role = cores::manifest_doc_role();
    if (!role)
        return false;
    std::unique_ptr<cores::IManifestStager> stager = role->stager_of(
        negotiated_.manifest_text(),
        negotiated_.manifest_rel().view(),
        vfs_
    );
    if (stager == nullptr)
        return false;
    belt_.offer(ManifestLadder{std::move(stager), negotiated_.manifest_rel()});
    return true;
}

void SessionOwner::finish_core_made_() noexcept {

    static constexpr CheatCatalog kNoCheats{};
    const MadeFacts made = std::exchange(per_start_.made, std::nullopt).value_or(MadeFacts{});
    cheat_catalog_cell_.publish(made.cheat_records ? negotiated_.cheats() : kNoCheats);
    per_start_.boot_restore = BootRestore::None;
    cmos_.bind(negotiated_.loaded_profile().cmos);
    reload_hold_ = ReloadHold{};
    if (made.restore_owed) {

        const auto row = cores::find_core(negotiated_.core_name().view());
        const bool boots = row && row->profile.reset.restore_boots;
        const cores::ConfigSlot slot{};
        if (saves_.load_slot(slot, CorrelationTag{}) == SlotLoad::Bound
            && boots
            && !ladder_.live()) {
            if (!bind_stage_for_ladder_())
                return;
            if (arm_restore_ladder_(saves_.slot_rel(slot))) {

                per_start_.boot_restore = BootRestore::Laddered;
                return;
            }
        }
    }
    order_session_up_();
}

bool SessionOwner::take_lw_enable_() noexcept {
    if (builder_.lw_enable().taken())
        return true;
    if (auto took = builder_.lw_enable().take(); !took) {
        end_bridge_session_();
        return false;
    }
    return true;
}

bool SessionOwner::bind_stage_for_ladder_() noexcept {
    if (rebooting_() || !builder_.stage().built_as(builder_.generation()))
        return true;
    if (!take_lw_enable_())
        return false;
    builder_.stage().raise(builder_.generation());
    stage_.serve();
    return true;
}

void SessionOwner::order_session_up_() noexcept {
    if (rebooting_())
        return refuse_rebooting_(phase::Stimulus::SessionUp);

    if (!take_lw_enable_())
        return;

    saves_.publish_slot_previews();
    const std::vector<RememberedFile> remembered = read_remembered_files_();

    const bool index0_taken = std::ranges::any_of(remembered, [](const RememberedFile& f) noexcept {
        return f.row.ioctl_index == proto::IoIndex{};
    });

    const std::string rbf = start_rbf_();

    const bool slot0_held = mounts_.read_remembered_mounts(remembered_files_);

    std::vector<std::string_view> remembered_exts;
    for (const RememberedFile& f : remembered) {
        std::string_view ext = infra::suffix_from_last_dot(f.path);
        if (!ext.empty())
            ext.remove_prefix(1);
        remembered_exts.push_back(ext);
    }
    const SessionUpFacts session_up{
        .index0_taken = index0_taken,
        .slot0_held = slot0_held,
        .remembered = !remembered.empty(),
        .status = negotiated_.saved_status(),
        .remembered_exts = remembered_exts
    };
    StartChain chain = StartChain::plan(start_facts_(rbf, session_up), vfs_);

    builder_.osd().raise(builder_.generation());

    if (builder_.ocram_osd().built_as(builder_.generation()))
        builder_.ocram_osd().raise(builder_.generation());
    const auto started = cores::find_core(negotiated_.core_name().view());
    const os::ZoneReading zone = started ? started->profile.rtc_zone : os::ZoneReading::Standard;

    proto::RtcImage rtc = proto::RtcImage::zero_date();
    const std::time_t now = std::time(nullptr);
    if (now == static_cast<std::time_t>(-1)) {
        std::fprintf(stderr, "mister: RTC clock read failed; the core starts with a zero date\n");
    } else if (const auto reading = os::shifted_local_time(now, zone); reading) {
        rtc = proto::rtc_image_at(*reading);
    } else {
        std::fprintf(
            stderr,
            "mister: RTC image failed (code %u site %u); zero date sent\n",
            static_cast<unsigned>(reading.error().code),
            static_cast<unsigned>(reading.error().site)
        );
    }

    const auto order_up = [&](const auto& up) {
        if (!push_gating(inbox_, tally_, ops_.sleeper, infra::make<proto::LinkOp>(up)))
            return false;
        per_start_.loading = CoreLoading::fed(SessionUpOrder{up}, switch_.bind_generation());
        return true;
    };

    const bool ordered = chain.holds_reset() ? order_up(proto::LinkOp::SessionUpHeld{.rtc = rtc})
                                             : order_up(proto::LinkOp::SessionUp{.rtc = rtc});

    if (!ordered) {
        mounts_.drop();
        give_up_start_(Errc::would_block, phase::Stimulus::StartRefused);
        return;
    }
    phase_edge_(phase::Stimulus::SessionUp);
    rtc_.arm(started ? started->profile.rtc_refresh : std::chrono::seconds{}, zone);

    builder_.sector().raise(builder_.generation());
    if (builder_.ocram_sector().built_as(builder_.generation()))
        builder_.ocram_sector().raise(builder_.generation());

    builder_.sys().raise(builder_.generation());

    builder_.pad().raise(builder_.generation());

    if (builder_.stage().lent() != builder_.generation()) {
        builder_.stage().raise(builder_.generation());
        stage_.serve();
    }

    builder_.lw_enable().arm_lines();
    if (auto held = builder_.lw_enable().confirm(); !held) {
        mounts_.drop();
        end_bridge_session_();
        return;
    }

    const std::string config = saves_.slot_rel(cores::kStartupSlot);
    const bool ladder = ladder_.arm_start(
        negotiated_.core_name(),
        {.index0_taken = index0_taken, .config = config},
        ladder_host_,
        negotiated_.folders()
    );
    per_start_.init_after_files = ladder && started && started->profile.reset.reinits;
    if (ladder)
        chain.yield_to_ladder();
    order_remembered_files_(remembered);
    per_start_.run.emplace(StartRun{.chain = std::move(chain)});
    step_start_chain_();
    if (per_start_.run
        && (belt_.any_live(kLoaderBusy)
            || !per_start_.run->next.ends(per_start_.run->chain.files())))
        tally_.start_chains_stepped.add();
    note_bootcore_();
}

void SessionOwner::note_bootcore_() {
    const UiRequest::LoadCore& up = switch_.pending();
    const svc::ConfigSnapshot& cfg = ini_.cell().sample().value;
    const bool front_end = up.path.empty() || names_front_end_image(up.path.view(), up.xml);
    if (!front_end) {
        bootcore_.keep_loaded_core(up.path.view());
        bootcore_.on_core_loaded(cfg, up.path.view());
    } else if (launcher_.hosts_front_end()) {
        bootcore_.on_hosted_front_end_loaded(cfg, up.path.view());
    } else {
        bootcore_.on_front_end_loaded(cfg, up.path.view());
    }
}

bool SessionOwner::start_burst_due_() const noexcept {
    return per_start_.run.has_value()
        && inbox_.ring().size() == 0
        && !sidecars_.live()
        && !belt_.any_live(kLoadBelt)
        && !content_.content_watched();
}

void SessionOwner::step_start_chain_() {
    if (!per_start_.run)
        return;
    StartRun& run = *per_start_.run;
    const std::span<const StartFile> files = run.chain.files();
    const std::size_t cap = run.chain.burst_cap();
    const std::span<const StartFile> burst = run.next.burst(files, cap);
    const bool tail = run.next.past(files, cap).ends(files);
    run.next = run.next.past_ordered(order_start_chain_(burst, tail));

    if (!run.next.ends(files) || belt_.any_live(kLoaderBusy) || content_.content_watched())
        return;

    if (run.chain.cheat_reset() && !run.reset_rode)
        order_(proto::LinkOp::ResetCheats{});
    if (run.chain.holds_reset())
        (void)bind_.release_start_hold();
    director_.restart_clock();

    servants_.begin_session();
    save_owners_.begin_session();
    machine_.order_reset();
    machine_.step(inbox_);
    mounts_.queue_boot_images(run.chain);
    per_start_.run.reset();
    mounts_.arm_next_mount(*this);
    order_end_loading_();
}

void SessionOwner::order_end_loading_() {
    if (!per_start_.loading.loading() || per_start_.run || mounts_.save_holds_load())
        return;
    if (rebooting_()) {
        per_start_.loading = CoreLoading{};
        return;
    }
    const proto::LinkOp::EndLoading end{.gen = per_start_.loading.gen()};
    if (!order_refusable_(end))
        return;
    (void)per_start_.loading.end(end);
}

void SessionOwner::step_servants_() {

    if (!negotiated_.core_live() || per_start_.run)
        return;
    const svc::ConfigSnapshot& cfg = ini_.cell().sample().value;
    servants_.step(
        ServantMounts::Facts{
            .profile = negotiated_.loaded_profile(),
            .folders = negotiated_.folders(),
            .shared_folder = cfg.shared_folder()
        },
        mounts_,
        *this
    );

    if (const infra::Tally refused = servants_.refused_names(); refused != refused_names_logged_) {
        refused_names_logged_ = refused;
        (void)log_.push(LogRec::Refusal{Errc::not_found, ERR_SITE()}, log_now_());
    }
    const std::optional<cores::SaveOwnersRow>& save_row = machine_.save_owners();
    if (!save_row)
        return;
    save_owners_.step(
        SaveOwnerMounts::Facts{
            .folder = negotiated_.folders().save,
            .stem = negotiated_.remembered_stem(),
            .row = *save_row,
            .gen = machine_.gen()
        },
        mounts_,
        *this
    );
}

std::vector<SessionOwner::RememberedFile> SessionOwner::read_remembered_files_() const {
    std::vector<RememberedFile> out;
    const auto& conf = negotiated_.conf_str();
    const RememberedStem& stem = negotiated_.remembered_stem();
    if (!conf || stem.empty())
        return out;
    if (remembered_files_ == RememberedFiles::Ignore)
        return out;
    for (const proto::ConfStrFileRow& row : conf->remembered_rows()) {
        std::string path = read_remembered_path(
            vfs_,
            stem,
            proto::FileRowId::file(row.ioctl_index)
        );
        if (!path.empty())
            out.push_back(RememberedFile{row, std::move(path)});
    }
    return out;
}

void SessionOwner::order_remembered_files_(std::span<const RememberedFile> files) {
    for (const RememberedFile& f : files) {
        auto cr = content_.content_for(f.row, f.path);
        if (!cr) {
            tally_.remembered_missed.add();
            continue;
        }
        cr->whole = true;
        cr->edge = ContentEdge::Silent;

        if (f.row.opensave && !vfs_.open(cr->path.view(), svc::OpenMode::Read)) {
            tally_.remembered_missed.add();
            continue;
        }
        const infra::Tally failed = tally_.files_failed;
        const infra::Tally drops = tally_.op_drops;
        (void)attach_row_savestates(f.row.opensave, cr->path.view());
        after_content_(content_.order_row_content(
            *cr,
            f.row.opensave,
            UiRequest::SaveChoice::User,
            kUncaused,
            per_start_.loading.phase(),
            *this
        ));
        (void)answer_choice_(UiRequest::Kind::LoadFile, kUncaused);
        if (tally_.files_failed != failed) {
            tally_.remembered_missed.add();
        } else if (tally_.op_drops == drops) {
            tally_.remembered_ordered.add();
            hold_slot_(
                proto::FileRowId::file(f.row.ioctl_index),
                SlotSource::Remembered,
                cr->path.view()
            );
        }
    }
}

StartChain::Facts SessionOwner::start_facts_(std::string_view rbf, const SessionUpFacts& up) const {
    const cores::CoreProfile& p = cores::profile_for(negotiated_.core_name().view());
    return StartChain::Facts{
        .rule = p.start,
        .pace = p.start_pace,
        .declared = p.start_assets,
        .home = negotiated_.folders().home.view(),
        .rbf = rbf,
        .manifest_load = negotiated_.made_with_manifest(),
        .generic_identity = negotiated_.terms().takes_start_chain,
        .index0_taken = up.index0_taken,
        .remembered = up.remembered,
        .slot0_held = up.slot0_held,
        .host_bits = p.host_bits,
        .status = up.status,
        .remembered_exts = up.remembered_exts,
        .settings_name = negotiated_.saved_cfg_stem().view()
    };
}

std::string SessionOwner::start_rbf_() const {
    const UiRequest::LoadCore& pending = switch_.pending();
    if (pending.path.empty() || pending.xml != XmlKind::Rbf)
        return {};
    auto rel = resolve_bitstream(vfs_, pending.path.view(), pending.xml);
    return rel ? std::move(*rel) : std::string{};
}

std::span<const StartFile> SessionOwner::order_start_chain_(
    std::span<const StartFile> files,
    bool tail
) {
    const bool whole = per_start_.run.has_value() && per_start_.run->chain.holds_reset();
    std::size_t i = 0;

    for (; i < files.size() && !belt_.any_live(kLoaderBusy); ++i) {
        const StartFile& f = files[i];
        const infra::Tally failed = tally_.files_failed;
        const infra::Tally drops = tally_.op_drops;
        if (f.at != proto::kFileStart) {
            order_rbf_tail_(f.path.view(), f.dest, f.at);
        } else {
            ContentRequest cr{};
            cr.path = f.path;
            cr.slot = f.dest;
            cr.whole = whole;

            cr.edge = tail && i + 1 == files.size() ? ContentEdge::ChainEnd : ContentEdge::Silent;
            after_content_(content_.perform_content(cr, per_start_.loading.phase()));
        }
        if (tally_.files_failed == failed && tally_.op_drops == drops) {
            tally_.start_assets_ordered.add();
            hold_slot_(proto::FileRowId::file(f.dest.io()), SlotSource::Start, f.path.view());
            const bool last = tail && i + 1 == files.size();
            if (last && f.at == proto::kFileStart && per_start_.run)
                per_start_.run->reset_rode = true;
        }
    }
    return files.first(i);
}

void SessionOwner::order_rbf_tail_(
    std::string_view path,
    proto::WideIoIndex dest,
    proto::FileOffset at
) {
    auto src = stream_open(vfs_, path, svc::OpenMode::ReadWhole);

    if (!src || !src->size.holds(at)) {
        tally_.files_failed.add();
        return;
    }
    const proto::FileSize tail = at.remaining_in(src->size);
    std::vector<std::uint8_t> buf = tail.zeroed<std::vector<std::uint8_t>>();
    if (!stream_read(*src->f, at, std::as_writable_bytes(std::span<std::uint8_t>(buf)))) {
        tally_.files_failed.add();
        return;
    }
    const std::string_view ext = infra::suffix_from_last_dot(path);
    LoadKey key(buf.size());
    key.feed(buf);
    const auto id = inbox_.intern_file(
        FileIntern{
            .bytes = std::move(buf),
            .ext = ext,
            .path = path,
            .crc = key.value(),
            .edge = ContentEdge::Silent
        }
    );
    if (!id) {
        tally_.files_failed.add();
        return;
    }

    if (!content_.order_content_tx(
            *id,
            ContentPick::ContentWatch{
                .total = tail.file_word<std::uint64_t>(),
                .crc = key.value(),
                .wire_index = dest,
                .cut_on_hold = true
            }
        )) {
        tally_.op_drops.add();
        return;
    }
    tally_.files_loaded.add();
}

void SessionOwner::on(const proto::LinkEvent::ConfStr& c) {
    log_conf_str_(c);
    if (!owes_switch_(c.bind_gen)) {
        tally_.stale_events.add();
        return;
    }
    if (rebooting_()) {
        const auto* w = phase_.in_stage<phase::AwaitConfStr>();
        return refuse_rebooting_(
            w != nullptr && w->loaded ? phase::Stimulus::ConfStrAccepted
                                      : phase::Stimulus::ConfStrUnawaited
        );
    }

    if (phase_.in_stage<phase::Refused>() != nullptr) {
        tally_.stale_events.add();
        return;
    }
    const auto* wait = phase_.in_stage<phase::AwaitConfStr>();
    const bool awaited = wait != nullptr && wait->loaded;

    if (c.read == proto::LinkEvent::ConfStrRead::Refused) {
        if (!awaited) {
            tally_.link_event_unhandled.add();
            return;
        }
        refuse_started_switch_(c.err, phase::Stimulus::ConfStrRefused);
        return;
    }
    const auto accepted = negotiated_.accept(c, aperture_);
    if (!accepted) {

        if (awaited) {
            refuse_started_switch_(accepted.error().code, phase::Stimulus::ConfStrRefused);
        } else {
            tally_.link_event_unhandled.add();
        }
        return;
    }
    phase_edge_(awaited ? phase::Stimulus::ConfStrAccepted : phase::Stimulus::ConfStrUnawaited);
    const proto::ConfStr& cs = accepted->get();
    const std::string_view name = cs.name();
    const bool identity_bound = bind_.identity(cs);
    const std::span<const proto::AxiLwDecl> lw = cs.lw_windows();

    hello_ocram_(negotiated_.ocram_presence());

    const bool manifest = build_has_manifest_(cs);
    const bool fabric = CoreBuilder::fabric_route(name, manifest);
    const std::optional<hal::LwOffset> owned = fabric
        ? builder_.claim_sector(
              {.name = name,
               .manifest = manifest,
               .irqs = cs.irq_bindings(),
               .lw = lw,
               .lw_presence = negotiated_.lw_presence(),
               .fabric_gen = fabric_gen_}
          )
        : std::nullopt;
    answer_irq_rows_(cs, lw, owned);
    bind_.joy(cs);

    proto::LinkOp::BindConfig op{};
    CoreIni::Resolved ini = ini_.resolve(name, negotiated_.pending_facts());
    const svc::ConfigSnapshot& cfg = ini.cfg;
    if (ini.waitmount_exhausted)
        op.waitmount_exhausted = true;
    if (ini.launcher)
        launcher_.latch(*ini.launcher, name, switch_.pending().path.view());
    op.osd_rotations = proto::osd_rotations_for(
        cfg.osd_rotate(),
        negotiated_.pending_facts().rotation
    );
    ini_.publish(cfg);

    op.conf = ini_.in_force_switches();

    route_stdout_(StdoutRouter::sink_for(cfg.debug_ini()));

    launcher_.publish(
        name,
        op.conf.has(proto::ConfSwitches::Bit::DirectVideo),
        switch_.pending().path.view()
    );

    op.cfg = negotiated_.key_names(cs, switch_.pending());

    if (cs.savestate().has_value() && !name.empty()) {
        (void)card_.ensure_dir(
            svc::card_rel(
                {svc::kSaveStateDir,
                 proto::savestate_folder({negotiated_.folders().save.view(), {}, manifest})}
            )
        );
    }
    op.savestate_dir_ready = cs.savestate().has_value();
    if (push_gating(inbox_, tally_, ops_.sleeper, infra::make<proto::LinkOp>(op)))
        live_.bound(op.conf);
    if (cores::profile_for(name).host.front_end)
        (void)bind_.front_end_pal(cfg.menu_pal());
    bind_.facts(negotiated_.pending_facts());
    const std::string_view uart_name = effective_name(name, negotiated_.pending_facts());
    const UartBinding uart = bind_.uart(uart_name, &cs);
    uart_view_.publish(
        uart_view_of(uart_name, uart, BindTail::UartCaps::of(&cs).tokens, negotiated_.conf_scope())
    );
    reset_occupancy_(cs);

    order_make_core_(MakeCoreFacts{.fabric = fabric, .identity_bound = identity_bound}, cfg);
}

bool SessionOwner::launcher_swap_held_() const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    return before_seats_ || switch_.switch_standing() || phase_.is(phase::PhaseKind::Recovering);
}

bool SessionOwner::launcher_swap_room_() const noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    return switch_.teardown_fits(*this);
}

void SessionOwner::on(const proto::LinkEvent::IdentityMismatch& w) noexcept {
    tally_.identities_fail.add();
    if (!owes_switch_(w.bind_gen))
        return;
    if (rebooting_())
        return refuse_rebooting_(
            w.at_accept ? phase::Stimulus::AcceptRefused : phase::Stimulus::IdentitySpent
        );
    const auto* wait = phase_.in_stage<phase::AwaitConfStr>();
    if (w.at_accept && wait != nullptr && wait->loaded) {

        if (w.err == Errc::fpga_not_ready && phase_.cores_made() != 0) {
            phase_.wedge();
            tally_.fabric_wedges.add();

            order_census_bind_(switch_.bind_generation());
            reboot_.settle(true);
            phase_edge_(phase::Stimulus::Reboot);
            return;
        }
        refuse_started_switch_(w.err, phase::Stimulus::AcceptRefused);
        return;
    }
    if (phase_.spend_identity_try(identity_poll_budget_))
        give_up_start_(w.err, phase::Stimulus::IdentitySpent);
}

void SessionOwner::on(const proto::LinkEvent::IdentityMatched& w) noexcept {
    tally_.identities_ok.add();
    if (!owes_switch_(w.bind_gen))
        return;
    if (rebooting_())
        return refuse_rebooting_(phase::Stimulus::IdentityMatched);
    negotiated_.note_identity(w);

    if (phase_.in_stage<phase::AwaitIdentity>() == nullptr) {
        negotiated_.note_width(w.width);
        negotiated_.note_lw_presence(w.lw);
        negotiated_.note_ocram_presence(w.ocram);
        return;
    }

    const BindOutcome bind = bind_link_rows(kLinkRows, inbox_, switch_.bind_generation());
    tally_.order_refusals.add(bind.decoders_refused);
    tally_.op_drops.add(bind.slots_refused);
    if (negotiated_.facts_pending()) {
        bind_.facts(negotiated_.pending_facts());
        negotiated_.facts_sent();
    }
    switch_.end(
        proto::LinkOp::ApplyCore{
            .loaded = switch_.pending_step_arg().loaded,
            .gen = switch_.bind_generation()
        }
    );
    phase_edge_(phase::Stimulus::IdentityMatched);
}

void SessionOwner::switch_minted(const UiRequest::LoadCore& req) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    negotiated_.forget_identity();
    readiness_.clear_owed();

    front_end_armed_ = !names_front_end_image(req.path.view(), req.xml);

    readiness_.disarm();
    launcher_.withdraw();
    note_memsz_(req);
}

void SessionOwner::minted_(phase::Stimulus cause) noexcept {
    live_.unbound();
    phase_edge_(cause);
    phase_edge_(phase::Stimulus::ParkPushed);
}

void SessionOwner::hello_ocram_(hal::OcramPresence presence) noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    const std::optional<hal::ocram::Nonce> nonce = builder_.ocram().prepare(presence, fabric_gen_);
    if (!nonce)
        return;
    const proto::LinkOp::OcramRun raise{.edge = hal::OcramRunEdge::Raise};
    if (!push_dropping(inbox_, tally_, raise)) {
        std::fprintf(stderr, "mister: OCRAM: the RUN raise found T-RT's ring full, no hello\n");
        return;
    }
    builder_.ocram().raised();
    bool good = builder_.ocram().handshake(*nonce);
    if (good)
        good = builder_.ocram().read_session().has_value();
    if (good)
        return;

    (void)push_dropping(inbox_, tally_, proto::LinkOp::OcramRun{.edge = hal::OcramRunEdge::Drop});
    (void)builder_.ocram().stop_after_drop();
}

void SessionOwner::drop_core_acts() {
    TASTY_SEAT_BODY(SessionOwner);

    if (download_lane_.granted() && download_lane_.unplayed()) {
        (void)
            push_dropping(inbox_, tally_, proto::LinkOp::OcramRun{.edge = hal::OcramRunEdge::Drop});
        (void)builder_.ocram().stop_after_drop();
    }
    download_lane_.close_window();
    drop_ladder_();
    content_.loader_memo() = cores::LoaderMemo{};
}

void SessionOwner::forget_core() noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    boot_companion_ = PathText{};
    forget_core_();
}

SessionOwner::LendAnswer SessionOwner::rearm_link_(proto::BindGeneration gen) noexcept {
    using Kind = LendAnswer::Kind;
    if (!link_lender_)
        return LendAnswer{Kind::Refused, Errc::link_absent};
    const auto lent = link_lender_->lend();
    if (!lent) {
        if (lent.error().code == Errc::would_block)
            return LendAnswer{Kind::Pending};
        return LendAnswer{
            Kind::Refused,
            lent.error().code == Errc::fabric_memory ? Errc::fabric_memory : Errc::link_absent
        };
    }
    if (order_refusable_(proto::LinkOp::RearmLink{.reach = *lent, .gen = gen})) {
        granted_ = gen;
        return LendAnswer{Kind::Lent};
    }

    link_lender_->withdraw();
    return LendAnswer{Kind::Refused, Errc::link_absent};
}

bool SessionOwner::link_stands_by_() const noexcept {
    return link_standing_ == hal::LinkStanding::StandsBy;
}

void SessionOwner::end_boot_unlinked_(Errc why) noexcept {
    if (!order_refusable_(
            proto::LinkOp::AbortSwitch{.why = why, .gen = proto::BindGeneration{kBootGen}}
        ))
        refuse_boot_order("BOOT ORDER: the ring refused AbortSwitch(link_absent)");
}

void SessionOwner::release_and_await_identity_(proto::BindGeneration gen) noexcept {
    order_(proto::LinkOp::ReleaseReset{});
    const bool bound = order_bind_decoders_(gen);

    negotiated_.note_width(hal::Width::Byte);
    negotiated_.note_lw_presence(hal::LwPresence{});
    negotiated_.note_ocram_presence(hal::OcramPresence{});
    if (bound)
        return;
    if (rebooting_())
        return refuse_rebooting_(phase::Stimulus::StartRefused);
    give_up_start_(Errc::would_block, phase::Stimulus::StartRefused);
}

void SessionOwner::admission_refused() noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    phase_edge_(phase::Stimulus::AdmissionRefused);
}

void SessionOwner::pause_wedged() noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    reboot_.settle(true);
    phase_edge_(phase::Stimulus::PauseWedged);
}

void SessionOwner::programmed(bool ok) {
    TASTY_SEAT_BODY(SessionOwner);
    readiness_.latch_load_ok(ok);
    fabric_gen_ = fabric_gen_.next();
    if (ok)
        negotiated_.latch_mra_facts(switch_.pending());
}

void SessionOwner::retire_lw_at_exit() noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    (void)builder_.lends().retire_all();
}

void SessionOwner::fabric_suspect() noexcept {
    TASTY_SEAT_BODY(SessionOwner);
    builder_.lends().abandon_all();
}

bool SessionOwner::ask_recovery_switch() {
    TASTY_SEAT_BODY(SessionOwner);
    if (rebooting_()) {
        refuse_rebooting_(phase::Stimulus::RecoveryAsk);
        return false;
    }

    if (phase_.kind() != phase::PhaseKind::Recovering)
        phase_edge_(phase::Stimulus::ReadyLost);
    const CoreSwitch::Asked asked = switch_.ask_or_refuse(
        launcher_.alias(switch_.pending()),
        switch_.pending_tag(),
        *this
    );
    if (asked == CoreSwitch::Asked::Yes)
        minted_(phase::Stimulus::RecoveryAsk);
    return switch_.switch_standing();
}

void SessionOwner::parkless_teardown() {
    TASTY_SEAT_BODY(SessionOwner);
    drop_ladder_();
    forget_core_();
    lend_wait_.reset();
    switch_.order_teardown();
}

bool SessionOwner::program_owed() const noexcept {
    return switch_.program_owed();
}

infra::ParkTimeout SessionOwner::wake_hint_ms(infra::ParkTimeout floor_ms) const noexcept {
    const auto until = [this](const os::Deadline& d, infra::ParkTimeout floor) noexcept {
        return infra::park_timeout_for(d.remaining(clock_.now()), floor);
    };

    if (const auto& owed = reboot_.owed()) {
        infra::ParkTimeout f = owed->ordered ? floor_ms : std::min(floor_ms, kLastOrderRetryMs);

        if (reboot_.committing())
            f = std::min(f, infra::ParkTimeout{proto::kSaveSettlePeriod});
        return until(reboot_.due(), f);
    }
    if (const auto due = director_.next_due())
        floor_ms = std::min(floor_ms, *due);

    if (lend_wait_)
        floor_ms = std::min(floor_ms, kLendRetryMs);

    if (scripts_.running())
        floor_ms = infra::sooner_of(floor_ms, ScriptRunner::kPumpPeriod);

    if (const auto due = live_.next_due())
        floor_ms = until(*due, floor_ms);

    if (const auto due = cmos_.next_due())
        floor_ms = until(*due, floor_ms);
    if (negotiated_.core_live()) {
        const std::chrono::milliseconds hold = negotiated_.loaded_profile().reset.reload_hold;
        const auto sample_ms = std::chrono::duration_cast<infra::ParkTimeout>(hold / kHoldSamples);
        if (hold > std::chrono::milliseconds::zero())
            floor_ms = std::min(floor_ms, sample_ms);
    }
    const bool owed = switch_.load_held() || (phase_.front_end_owed() && !before_seats_);
    const bool ask_due = owed && !switch_.switch_standing() && !readiness_.recovering();
    if (switch_.last_order_owed() || ask_due)
        return floor_ms < kLastOrderRetryMs ? floor_ms : kLastOrderRetryMs;

    if (save_owners_.owes() && mounts_.idle())
        floor_ms = std::min(floor_ms, kLastOrderRetryMs);

    const bool lane_parked = download_lane_.parked();

    if (ladder_host_.stage_waiting())
        floor_ms = std::min(floor_ms, kStagePollMs);
    if (rung_wait_() != Wait::None && !lane_parked) {
        floor_ms = std::min(floor_ms, download_lane_.granted() ? kLastOrderRetryMs : kPieceRetryMs);
    }
    if (download_lane_.polls() && floor_ms > kLastOrderRetryMs)
        floor_ms = kLastOrderRetryMs;
    if (const auto due = phase_.bound(); due && start_bound_ != std::chrono::milliseconds::zero())
        floor_ms = until(*due, floor_ms);
    if (!switch_.receipt_held() || readiness_.recovering())
        return floor_ms;

    if (switch_.lease_holding())
        return std::min(floor_ms, kLastOrderRetryMs);
    return until(switch_.pause_due(), floor_ms);
}

void SessionOwner::on(const proto::LinkEvent::RebootQuiesced& e) {

    const auto& owed = reboot_.owed();
    if (!owed || !owed->ordered || owed->commit || e.seq != owed->seq) {
        tally_.stale_events.add();
        return;
    }
    reboot_.quiesced();
    phase_edge_(phase::Stimulus::RebootQuiesced);
}

void SessionOwner::phase_edge_(phase::Stimulus on, Errc why) noexcept {
    judge_(phase_.take(on, facts_of(switch_, negotiated_, reboot_, why)), on);
}

void SessionOwner::judge_(const phase::SwitchPhase::Taken& t, phase::Stimulus on) noexcept {
    if (t.origin != phase::Origin::Tolerance)
        return;
    (void)log_.push(
        LogRec::PhaseTolerated{.gen = t.log_gen(), .phase = t.at, .under = t.under, .stimulus = on},
        log_now_()
    );
    if constexpr (kSeatChecksEnabled) {
        char text[112];
        const auto width = [](std::string_view v) {
            return static_cast<int>(v.size());
        };
        const std::string_view s = phase::name(on);
        const std::string_view p = phase::name(t.at);
        const std::string_view u = phase::name(t.under);
        if (t.at == t.under) {
            (void)std::snprintf(
                text,
                sizeof text,
                "SWITCH PHASE: tolerated %.*s in %.*s",
                width(s),
                s.data(),
                width(p),
                p.data()
            );
        } else {
            (void)std::snprintf(
                text,
                sizeof text,
                "SWITCH PHASE: tolerated %.*s in %.*s over %.*s",
                width(s),
                s.data(),
                width(p),
                p.data(),
                width(u),
                u.data()
            );
        }
        fatal(Error{Errc::negotiation, ERR_SITE(), 0}, text);
    }
}

void SessionOwner::end_rebooting_switch_() noexcept {
    if (switch_.drop_receipt())
        refuse_rebooting_(phase::Stimulus::ParkComplete);
    owner_events_.push(
        Event::SessionFailed{.why = Errc::negotiation},
        Event::Head{ERR_SITE(), {}, switch_.pending_tag()}
    );
    abort_start_(Errc::negotiation);
}

bool SessionOwner::rebooting_() const noexcept {
    return phase_.is(phase::PhaseKind::Rebooting);
}

void SessionOwner::refuse_rebooting_(phase::Stimulus on) noexcept {
    if (phase_.refuse(on))
        return;
    fatal(
        Error{Errc::negotiation, ERR_SITE(), 0},
        "SWITCH PHASE: a reboot's refusal found no Refusal row"
    );
}

void SessionOwner::answer_irq_rows_(
    const proto::ConfStr& cs,
    std::span<const proto::AxiLwDecl> lw,
    std::optional<hal::LwOffset> owned
) noexcept {
    DoorbellStats stats{};
    for (const proto::IrqBinding& b : cs.irq_bindings()) {
        stats.declared.add();
        if (owned && b.cause_base == *owned && CoreBuilder::fabric_owned(b, lw)) {
            stats.bound.add();
            continue;
        }
        stats.refusals.add();
        (void)log_.push(LogRec::DoorbellPolling{.why = Errc::negotiation}, log_now_());
    }
    tally_.crossed.doorbell.publish(stats);
}

void SessionOwner::log_conf_str_(const proto::LinkEvent::ConfStr& c) noexcept {
    const auto* wait = phase_.in_stage<phase::AwaitConfStr>();
    const bool awaited = owes_switch_(c.bind_gen) && wait != nullptr && wait->loaded;
    (void)log_.push(
        LogRec::ConfStrArrived{
            .bind_gen = c.bind_gen,
            .phase = phase_.kind(),
            .under = phase::kind(phase_.stage()),
            .awaited = awaited
        },
        log_now_()
    );
}

void SessionOwner::log_program_failed_() {
    (void)log_.push(LogRec::ProgramFailed{.why = switch_.tally().last_program_error}, log_now_());
    if (const auto sha = switch_.pending_image_digest())
        (void)log_.push(LogRec::ProgramImage{.sha = sha->prefix()}, log_now_());
}

std::chrono::nanoseconds SessionOwner::log_now_() const noexcept {
    return os::since_boot(clock_.now());
}

void SessionOwner::phase_after_watch_(const std::optional<ReadinessWatch::End>& end) noexcept {
    if (!end)
        return;
    if (const auto* reboot = std::get_if<ReadinessWatch::Reboot>(&*end)) {
        reboot_.settle(reboot->cold);
        return phase_edge_(phase::Stimulus::ProbeExhausted);
    }
    if (phase_.kind() != phase::PhaseKind::Recovering)
        return;
    phase_edge_(phase::Stimulus::ProbeOk);
}

}
