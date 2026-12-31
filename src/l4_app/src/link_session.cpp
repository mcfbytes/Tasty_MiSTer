// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/link_session.h"

#include "app/delivered.h"
#include "app/core_switch.h"
#include "app/log_clock.h"
#include "app/disk_relays.h"
#include "app/pcm/mailbox_relay.h"
#include "app/save_upload_relay.h"
#include "infra/byte_view.h"

#include "app/core_init.h"

#include "svc/disc/prefetch_park.h"

#include "app/input/rumble_players_cell.h"

#include "app/osd_wire.h"
#include "app/window_job_service.h"
#include "cores/window_job.h"
#include "app/ini_parse.h"
#include "app/link_rx_channel.h"
#include "app/link_tx_channel.h"
#include "app/link_event_facts.h"
#include "app/link_op_dispatch.h"
#include "app/link_op_facts.h"
#include "app/link_op_pad.h"
#include "app/cheat_apply.h"
#include "app/encoder_roles.h"
#include "app/tx_digest_cell.h"
#include "proto/bit_field.h"
#include "proto/image_bracket.h"
#include "proto/osd_surface.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "app/link_session_parts.h"
#include "app/slot_moves.h"
#include "app/video_wire.h"
#include "cores/cheat_engine.h"
#include "cores/cd_diagnostics.h"
#include "cores/config_slots.h"
#include "cores/dip_switches.h"
#include "cores/option_rows.h"
#include "cores/save_upload.h"
#include "cores/sector_kick.h"
#include "cores/staging_core.h"
#include "cores/mounted_path.h"
#include "cores/generic_core.h"
#include "cores/host_bit_row.h"
#include "infra/prelude.h"
#include "reactor/executive.h"
#include "svc/audio_service.h"
#include "svc/config.h"
#include "svc/config_parser.h"
#include "svc/config_snapshot.h"
#include "proto/save_request.h"
#include "proto/link/spi_fio_queue.h"
#include "proto/link/spi_frame.h"
#include "proto/link/link.h"
#include "proto/link/wire.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

LinkBinder::Wiring binder_wiring(const LinkSessionParts& parts) noexcept {
    return LinkBinder::Wiring{
        .exec = parts.exec,
        .state = parts.core_state,
        .feeder = parts.services.feeder,
    };
}

enum class KeptFor : std::uint8_t { Nothing, End, Restart };

struct KeptOpRoutes {
    template <class A>
    static constexpr bool routed = std::is_same_v<A, proto::LinkOp::DropCore>
        || std::is_same_v<A, proto::LinkOp::RebootNow>
        || std::is_same_v<A, proto::LinkOp::WriteStatus>;
};

struct KeptOp {
    using Result = KeptFor;

    KeptFor on(const proto::LinkOp::DropCore&) const noexcept { return KeptFor::End; }

    KeptFor on(const proto::LinkOp::RebootNow& a) const noexcept {
        return a.quiesce ? KeptFor::End : KeptFor::Nothing;
    }

    KeptFor on(const proto::LinkOp::WriteStatus& a) const noexcept {
        const bool raises = a.field == proto::kResetField
            && a.value == proto::FieldValue::flag(true);
        return raises ? KeptFor::Restart : KeptFor::Nothing;
    }

    KeptFor misrouted(const proto::LinkOp&) const noexcept { return KeptFor::Nothing; }
};

}

static constexpr infra::ErrorSite kAdviseSite{ERR_SITE()};

LinkSession::LinkSession(
    hal::ISpiTransport& link,
    hal::ICoreSignals& signals,
    hal::IPinSampleSource& samples,
    hal::LinkStanding standing,
    EventQueue<SeatTag::RT>& events,
    const LinkSessionParts& parts
) noexcept
    : standing_(standing),
      board_link_(parts.board_link),
      wire_(link, infra::OptRef<proto::IFioTenant>{parts.services.saves}),
      binder_(binder_wiring(parts)),
      signals_(signals),
      fenced_signals_(signals),
      machine_(events, parts.log_lane),
      vfs_(parts.vfs),
      discs_(parts.services.discs),
      mailbox_(parts.services.mailbox),
      disks_(parts.services.disks),
      saves_(parts.services.saves),
      nvram_(parts.vfs, parts.services.saves, parts.log_lane),
      window_jobs_(parts.services.window_jobs),
      link_inbox_(parts.link_inbox),
      ui_inbox_(parts.ui_inbox),
      input_inbox_(parts.input_inbox),
      link_rx_(parts.link_rx),
      out_{parts.router},
      sampler_(
          samples,
          parts.router,
          static_cast<const proto::ISessionLive&>(*this),
          parts.pin_levels
      ),
      identity_record_cell_(parts.identity_record_cell),
      boot_(machine_, fenced_signals_),
      video_(parts.video),
      osd_(parts.osd),
      osd_mask_decoder_(parts.router, static_cast<const proto::IOsdFocus&>(*this)),
      osd_mask_cell_(parts.osd_mask_cell),
      identity_(parts.cells.identity),
      ops_(parts.board_ops),
      reboot_(
          RebootAnswer::Wiring{
              .window_jobs = parts.services.window_jobs,
              .storage_life = parts.services.storage_life
          }
      ),

      fabric_cell_(parts.fabric_cell),
      switch_park_(parts.switch_park),
      session_level_(parts.session_level_cell),
      session_(proto::link::CoreSession::detached(signals, infra::OptRef{frames_})),
      uart_(parts.uart_handoffs),
      log_lane_(parts.log_lane.producer()),
      diag_(parts.diag_cell),
      diag_ask_(parts.diag_ask),
      cheats_(parts.cheats),
      save_copy_(parts.save_copy),
      options_(
          parts.option_cell,
          parts.config_value_cell,
          parts.cells.dip_labels,
          parts.cells.dip_choices,
          parts.input_emitter
      ),
      clock_(parts.clock),
      terms_{
          .clock = parts.clock,
          .bulk = binder_.grant_bulk(),
          .discs = parts.services.discs,
          .mailbox = parts.services.mailbox,
          .feeder = parts.services.feeder,
          .vfs = parts.vfs,
          .disk = parts.services.disks.ports(),
          .disk_activity = parts.disk_activity,
          .remount = parts.remount,
          .mount_reads = parts.mount_reads,
          .mount_refusals = parts.mount_refusals,
          .save_keeper = parts.save_keeper,
          .save_copy = parts.save_copy,
          .aperture = parts.fpga_mem,
          .aperture_node = parts.aperture_node,
          .doorbells = parts.doorbells,
          .lw_window = parts.lw_window,
          .lw_image = parts.lw_image,
          .lw_header = parts.lw_header,
          .doorbell_nodes = parts.doorbell_nodes,
          .doorbell_cpus = parts.doorbell_cpus
      },
      slot_bindings_(
          SlotBindings::Wiring{
              .clock = parts.clock,
              .cheats = parts.cheats,
              .link_rx = parts.link_rx,
              .advise_site = kAdviseSite,
              .log_lane = parts.log_lane,
              .save_backends = parts.services.save_backends,
              .vfs = parts.vfs,
              .storage_life = parts.services.storage_life,
              .disc_backend = parts.services.disc_backend,
              .prefetch = parts.services.prefetch,
              .storage_channel = parts.storage_channel,
              .slot_desk = parts.slot_desk,
              .disk_activity = parts.disk_activity,
              .mount_status_cell = parts.mount_status_cell,
              .save_extent_cell = parts.save_extent_cell,
              .save_load_cell = parts.save_load_cell
          }
      ),
      rows_(
          SessionRows::Wiring{
              .signals = signals,
              .router = parts.router,
              .live = static_cast<const proto::ISessionLive&>(*this),
              .session = session_,
              .slot_bindings = slot_bindings_,
              .osd = parts.osd,
              .rumble_players = parts.rumble_players,
              .status_cell = parts.status_cell,
              .status_snapshots = parts.status_snapshots,
              .wheel_players = parts.wheel_players
          }
      ),
      f12_mod_poll_(
          parts.router,
          static_cast<const proto::ISessionLive&>(*this),
          rows_.poll_params(),
          proto::user_io::PollShape::F12ModPoll
      ),
      tenancy_(
          CoreTenancy::Wiring{
              .bay = parts.bay,
              .releases = parts.bay_releases,
              .advise_site = kAdviseSite,
              .clock = parts.clock,
              .log_lane = parts.log_lane,
              .storage_life = parts.services.storage_life,
              .mailbox = parts.services.mailbox,
              .disks = parts.services.disks,
              .discs = parts.services.discs
          }
      ),
      encoder_(parts.osd, parts.input_emitter),
      held_(
          HeldTransfer::Wiring{
              .machine = machine_,
              .advise_site = kAdviseSite,
              .cheats = parts.cheats,
              .osd = parts.osd,
              .window_jobs = parts.services.window_jobs,
              .file_tx_level_cell = parts.file_tx_level_cell
          }
      ) {}

LinkSession::~LinkSession() = default;

std::string_view LinkSession::conf_str_name() const noexcept {
    return bindings_.core_name();
}

bool LinkSession::core_supports_mgl() const noexcept {

    if (!session_.terms().plays_mgl)
        return false;
    return bindings_.record().mgl_playable;
}

void LinkSession::reset_video_geometry() {
    TASTY_SEAT_BODY(LinkSession);
    video_.reset_geometry(core_edge_seq_);
}

void LinkSession::bind_video_prelude() {
    TASTY_SEAT_BODY(LinkSession);
    video_.bind_core(core_edge_seq_, bindings_.generation(), clock().now());
}

bool LinkSession::prelude_settled() const noexcept {
    return video_.prelude_settled(clock().now());
}

void LinkSession::publish_core_identity() {
    TASTY_SEAT_BODY(LinkSession);
    publish_identity();
}

void LinkSession::publish_identity() {

    identity_.publish(bindings_.record().identity);
}

void LinkSession::push(const Event::SessionAdvisory& a) {
    machine_.advise(a, kAdviseSite);
}

void LinkSession::take_park_ask_() noexcept {
    const bool was = park_.engaged();
    park_.poll(switch_park_);
    if (!was && park_.engaged())
        release_pads_();
}

void LinkSession::publish_fabric_() {

    fabric_.refresh(fabric_cell_, clock().now());
}

LinkSession::RoundEntry LinkSession::poll(bool tick) {
    TASTY_SEAT_BODY(LinkSession);

    const bool live_at_entry = session_live();

    video_.take_ui_cells();
    const os::RawMonotonicClock::time_point round_at = clock().now();
    const bool prelude_settled_now = video_.prelude_settled(round_at);

    settle_frames();
    disks_.see_played(round_at);

    if constexpr (kSeatChecksEnabled) {
        if (wire_.line().core_holds() != wire_.port().posted())
            fatal(
                Error{Errc::contract, ERR_SITE(), 0},
                "the line and the port disagree on a posted word"
            );
    }
    settle_leaving_();

    if (service_image_()) {
        if (tick)
            publish_fabric_();
        take_park_ask_();
        return RoundEntry{.live = live_at_entry};
    }

    if (wire_.line().busy()) {
        if (tick)
            publish_fabric_();
        take_park_ask_();

        if (park_.asked())
            session_.abandon_configure(wire_);
        if (held_.hold_wire(park_.asked(), transfer_ctx()))
            return RoundEntry{.live = live_at_entry};
    }

    if (frames_.busy()) {
        if (tick)
            publish_fabric_();
        take_park_ask_();
        return RoundEntry{.live = live_at_entry};
    }

    if (tick && live_at_entry) {

        sampler_.service(wire_.line().taken());
        const hal::PinSample& g = sampler_.level();

        core_ready_ = g.ready;
        if (core_ready_) {
            const hal::ButtonMask but = g.buttons;

            if (prelude_settled_now) {

                (void)video_.update_but_sw(wire_, but, osd_.has_focus());

                (void)osd_.reassert_show(wire_.port());
            }
        }
    }

    if (tick)
        publish_fabric_();

    take_park_ask_();
    return RoundEntry{.live = live_at_entry};
}

void LinkSession::tick(RoundEntry entry) {
    TASTY_SEAT_BODY(LinkSession);
    if (wire_.line().busy() || frames_.busy()) {
        publish_diag();
        return;
    }
    tell_user_();
    const bool live_at_entry = entry.live;
    {
        const infra::OptRef<cores::Core> current = tenancy_.core();
        const auto role = current.has_value() ? current->window_save()
                                              : infra::OptRef<cores::IWindowSave>{};
        if (const auto act = window_jobs_.service(role))
            held_.publish_window_level(*act, true, transfer_ctx());
    }

    reboot_.answer_reboot(*this, reboot_ctx());

    if (live_at_entry && session_live() && core_ready_) {
        proto::link::Link link{wire_.port()};
        video_.on_rt_round(link, os::since_boot(clock().now()).count());
    }

    const auto cd = tenancy_.core().has_value() ? tenancy_.core()->cd_diagnostics()
                                                : infra::OptRef<const cores::ICdDiagnostics>{};
    if (cd) {
        if (const std::optional<svc::disc::DiscCounters> dc = cd->disc_counters(); dc.has_value()) {
            disc_counters_ = *dc;
        }

        if (const auto f = cd->cd_flow(); f.has_value()) {
            cd_flow_ = *f;
            cd_egress_abandons_ = wire_.queue_stats().abandons;
        }
    }

    if (park_.asked()) {
        const bool torn_down = witness_.drained_at(park_.gen(), encoder_);

        const bool held_back = !torn_down || binder_.bridge_windows_live() || tenancy_.drop_owed();

        if (!held_back && board_link_)
            board_link_->quiesce();
        park_.step(switch_park_, held_back);
    }

    publish_diag();
}

void LinkSession::tell_user_() noexcept {
    if (!session_live_())
        return;
    if (const std::optional<InfoId> lost = nvram_.take_lost_notice())
        machine_.advise(Event::InfoRequest{.id = *lost}, kAdviseSite);
    const infra::OptRef<cores::Core> current = tenancy_.core();
    const auto cheats = current ? current->cheat_engine() : infra::OptRef<cores::ICheatEngine>{};
    if (!cheats)
        return;
    switch (cheats->take_notice()) {
        case cores::CheatNotice::None:
            return;
        case cores::CheatNotice::BadCode:
            machine_.advise(Event::InfoRequest{.id = InfoId::CheatCodeInvalid}, kAdviseSite);
            return;
        case cores::CheatNotice::NoEngine:
            machine_.advise(Event::InfoRequest{.id = InfoId::CheatEngineFailed}, kAdviseSite);
            return;
    }
}

Delivered LinkSession::deliver(
    const proto::LinkOp& op,
    const ILinkTxReader& tx,
    bool windows_closed
) noexcept {

    const infra::OptRef<cores::Core> live_core = tenancy_.core();
    const EncoderRoles roles{
        .cheats = infra::OptRef<ICheatApply>{cheats_},
        .cheat_call = {.core = live_core, .fio_held = wire_.line().downloading()},
        .acts = infra::OptRef<ICoreOptionActs>{options_}
    };
    const LinkOpCtx::PeerRings peers{.ui = ui_inbox_, .input = input_inbox_};
    const LinkOpCtx ctx{
        .tx = tx,
        .windows_closed = windows_closed,
        .live = session_live_(),
        .loading = loading_.phase(),
        .core_ready = core_ready_,
        .roles = infra::OptRef<const EncoderRoles>{roles},
        .core = live_core,
        .peers = infra::OptRef<const LinkOpCtx::PeerRings>{peers}
    };
    const auto kind = infra::kind_of(op);
    ILinkEncoder::Outcome r = ILinkEncoder::Outcome::Dropped;
    bool spent = false;
    Delivered::Edge edge = Delivered::Edge::None;
    if (admitted(window_for(kind), ctx)) {
        switch (target_for(kind)) {
            case OpTarget::Wire: {
                const WireCtx wx = wire_ctx();
                r = infra::dispatch<LinkOpRoutes<OpTarget::Wire>>(op, encoder_, ctx, wx);
                break;
            }
            case OpTarget::Session:
                r = infra::dispatch<LinkOpRoutes<OpTarget::Session>>(op, *this, ctx);
                break;
            case OpTarget::Transfer: {
                const TransferCtx transfer = transfer_ctx();
                const auto
                    d = infra::dispatch<LinkOpRoutes<OpTarget::Transfer>>(op, held_, ctx, transfer);

                if (d.edge == Delivered::Edge::DownloadClosed)
                    osd_mask_decoder_.rearm();
                r = d.outcome;
                spent = d.round_spent;
                edge = d.edge;
                break;
            }
            case OpTarget::Mount: {
                const svc::Generation closed = slot_bindings_.save_bracket_gen();
                const MountCtx mx = mount_ctx();
                r = infra::dispatch<LinkOpRoutes<OpTarget::Mount>>(op, slot_bindings_, ctx, mx);

                if (slot_bindings_.save_bracket_gen() != closed)
                    osd_mask_decoder_.rearm();
                break;
            }
            case OpTarget::Options: {
                const CoreOptionCells::Ctx cx{*this, wire_};
                r = infra::dispatch<LinkOpRoutes<OpTarget::Options>>(op, options_, ctx, cx);
                break;
            }
            case OpTarget::Frame: {

                const auto
                    d = infra::dispatch<LinkOpRoutes<OpTarget::Frame>>(op, video_, ctx, wire_);
                r = d.outcome;
                spent = d.round_spent;
                break;
            }
            case OpTarget::kCount:
                r = misrouted(op, ctx);
                break;
        }
    } else {

        const TransferCtx transfer = transfer_ctx();
        const auto d = infra::dispatch<LinkOpAnswerRoutes>(op, held_, ctx, AnswerOnly{}, transfer);
        r = d.outcome;
        spent = d.round_spent;
    }
    if (r == ILinkEncoder::Outcome::Dropped) {
        tally_.link_op_drops.add();
    } else {
        tally_.link_ops_encoded.add();
        if (r == ILinkEncoder::Outcome::EncodedStatusChange) {
            rows_.publish_status_word(rows_ctx());
            if (const auto core = tenancy_.core())
                core->status_changed();
        }
    }

    if (slot_moves_for(kind) != SlotMoves::None)
        settle_doors_();
    return Delivered{r, spent, edge};
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::BindDecoders& a,
    const LinkOpCtx&
) noexcept {
    switch (a.table) {
        case proto::LinkOp::DecoderTable::Census: {

            const bool reached = witness_.already_advised(a.gen) || names_park_(a.gen);
            witness_.note_census(a.gen, reached);
            std::array<reactor::LinkDecoderDecl, kMaxServices> rows{};

            const bool dead = machine_.state() == SessionState::Failed;
            const RowsCtx rc = rows_ctx();
            const auto census = dead ? std::span<const reactor::LinkDecoderDecl>{}
                                     : rows_.census_rows(rows, tenancy_.core(), rc);
            if (auto r = rows_.rebind_census(census, tenancy_.core(), rc); !r) {
                return ILinkEncoder::Outcome::Dropped;
            }
            return ILinkEncoder::Outcome::Encoded;
        }
        case proto::LinkOp::DecoderTable::PreSession:
            if (auto r = rows_.rebind_pre_session(a.gen, tenancy_.core(), rows_ctx()); !r) {
                return ILinkEncoder::Outcome::Dropped;
            }
            return ILinkEncoder::Outcome::Encoded;
    }
    return ILinkEncoder::Outcome::Dropped;
}

ILinkEncoder::Outcome LinkSession::on(const proto::LinkOp::DropCore& a, const LinkOpCtx&) noexcept {
    loading_.end(a);

    take_park_ask_();
    if (park_.asked()) {

        witness_.note_drop(park_.gen(), encoder_);
    }
    leaving_.clear();
    core_edge_seq_ = core_edge_seq_.next();
    mailbox_.forget();
    saves_.forget(wire_);
    if (const auto r = detach(); !r) {
        tally_.last_error = r.error();
        fail_machine_();
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::LoadFacts& a,
    const LinkOpCtx& ctx
) noexcept {
    const infra::OptRef<cores::Core> current = tenancy_.core();

    if (!current.has_value() || machine_.state() == SessionState::Failed) {
        tally_.load_facts_refusals.add();
        return ILinkEncoder::Outcome::Dropped;
    }

    const infra::OptRef<const InternedFile> image = ctx.tx.file(a.image);
    const infra::OptRef<const InternedFile> save = ctx.tx.file(a.save);
    const Ex<cores::RowsMoved> applied = current->apply_load_facts(
        wire_,
        ctx.tx.bytes(a.facts),
        {.image = image ? image->path.view() : std::string_view{},
         .save = save ? save->path.view() : std::string_view{}}
    );
    if (!applied) {
        tally_.load_facts_refusals.add();
        if (a.mount == proto::LinkOp::LoadFacts::Mount::AtClose)
            held_.note_facts_refused();
        return ILinkEncoder::Outcome::Dropped;
    }

    if (*applied == cores::RowsMoved::Yes)
        options_.publish_option_table(current);

    if (a.mount == proto::LinkOp::LoadFacts::Mount::Now) {
        if (const auto channel = current->save_channel())
            slot_bindings_.mount_save_channel(
                wire_.port(),
                *channel,
                tenancy_.poisoned_slots(),
                true,
                tally_
            );
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::ResetCheats&,
    const LinkOpCtx&
) noexcept {
    const infra::OptRef<cores::Core> current = tenancy_.core();
    if (!current.has_value())
        return ILinkEncoder::Outcome::Dropped;
    if (!bindings_.declares_cheats())
        return ILinkEncoder::Outcome::Encoded;

    if (wire_.line().downloading())
        return ILinkEncoder::Outcome::Dropped;
    TxDigest loaded{};
    loaded.gen = bindings_.generation();
    loaded.kind = TxDigest::Kind::Load;
    loaded.crc = current->last_tx_crc();
    cheats_.content_loaded(wire_, *current, loaded);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::MailboxWrite& a,
    const LinkOpCtx&
) noexcept {
    if (!tenancy_.core().has_value() || machine_.state() != SessionState::Running) {
        tally_.mailbox_write_drops.add();
        return ILinkEncoder::Outcome::Dropped;
    }
    if (a.opcode == proto::LinkOp::MailboxWrite::kNoCommand) {
        mailbox_.bind(a.poll, a.gen);
        return ILinkEncoder::Outcome::Encoded;
    }
    const auto w = proto::command_words(a.opcode, a.words);
    bool queued = wire_.append_command(w).has_value();
    if (!queued) {
        (void)wire_.flush();
        queued = wire_.append_command(w).has_value();
    }
    (void)wire_.flush();
    mailbox_.bind(a.poll, a.gen);
    if (!queued) {
        tally_.mailbox_write_drops.add();
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(const proto::LinkOp::OcramRun& a, const LinkOpCtx&) noexcept {
    if (!board_link_)
        return ILinkEncoder::Outcome::Dropped;
    board_link_->ocram_run(a.edge);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::RearmLink& a,
    const LinkOpCtx&
) noexcept {
    const bool at_boot = a.gen == proto::BindGeneration{kBootGen};
    if (!at_boot && (!park_.parked() || !names_park_(a.gen))) {
        tally_.stale_owner_steps.add();
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!board_link_ || !board_link_->rearm(a.reach))
        return ILinkEncoder::Outcome::Dropped;
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::AdoptCore& a,
    const LinkOpCtx&
) noexcept {
    leaving_.clear();
    if (!bindings_.bind_record(identity_record_cell_, a))
        tally_.identity_record_refusals.add();
    const auto made = tenancy_.adopt(wire_, a, tenancy_ctx());

    const std::optional<xthread::PoolSlot> held = tenancy_.bay().slot_of(tenancy_.adopted_slot());
    const infra::OptRef<const BuiltCore> slot = held
        ? infra::OptRef<const BuiltCore>{tenancy_.bay().at(*held)}
        : infra::OptRef<const BuiltCore>{};
    bind_routes_(
        slot ? infra::OptRef<const SessionRoutes>{slot->routes}
             : infra::OptRef<const SessionRoutes>{},
        slot ? slot->gen : proto::BuildGeneration{},
        made.has_value(),
        slot ? slot->frame_lane : OcramFrameGrant{}
    );
    const infra::OptRef<cores::Core> current = tenancy_.core();

    if (!out_.push(
            proto::LinkEvent::CoreMade{
                .made = made.has_value(),
                .restore_owed = made.has_value()
                    && current.has_value()
                    && current->config_slots().has_value(),
                .bind_gen = bindings_.generation(),
                .err = made.has_value() ? Errc{} : made.error().code
            }
        ))
        tally_.core_made_drops.add();
    if (!made) {

        release_pads_();
        (void)binder_.unbind_session();
        tally_.last_error = made.error();
        fail_machine_();
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

bool LinkSession::drops_live_pad(const proto::LinkOp& op) noexcept {
    if (!encoder_.pads_relayed())
        return false;
    LinkOpJoyPort pad;
    if (!infra::dispatch<LinkOpPadRoutes>(op, pad))
        return false;
    tally_.pad_ops_off_carrier.add();
    return true;
}

void LinkSession::count_off_link(OffLinkCount what) noexcept {
    switch (what) {
        case OffLinkCount::Refused:
            tally_.off_link_op_refusals.add();
            return;
        case OffLinkCount::Overflowed:
            tally_.off_link_op_overflows.add();
            return;
    }
}

void LinkSession::bind_routes_(
    infra::OptRef<const SessionRoutes> routes,
    proto::BuildGeneration gen,
    bool made,
    const OcramFrameGrant& frame_lane
) noexcept {

    frames_.unbind();
    if (!(made && routes && !link_carries(routes->frames) && frame_lane_.bind(frame_lane)))
        frame_lane_.unbind();
    osd_.bind_frames(infra::OptRef{frames_});
    video_.bind_frames(infra::OptRef{frames_});
    disks_.bind_frames(infra::OptRef{frames_});
    osd_.bind_rows(routes ? routes->osd : Carrier::Spi);
    encoder_.bind_pads(wire_.port(), routes ? routes->pads : Carrier::Spi, gen);

    rows_.bind_status_route(routes ? routes->status : Carrier::Spi, gen);

    rows_.bind_events_route(routes ? routes->events : Carrier::Spi);

    rows_.bind_block_poll(made && routes ? routes->block_poll() : proto::link::BlockPollRoute::Spi);

    held_.bind_downloads(made && routes ? routes->downloads : Carrier::Spi);

    slot_bindings_.slots().bind_doors(
        made && routes && routes->lane_blocks ? gen : proto::BuildGeneration{}
    );
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::SessionUp& a,
    const LinkOpCtx&
) noexcept {
    if (const auto r = perform_session_up_(SessionUpOrder{a}); !r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::SessionUpHeld& a,
    const LinkOpCtx&
) noexcept {
    if (const auto r = perform_session_up_(SessionUpOrder{a}); !r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::BindFacts& a,
    const LinkOpCtx& ctx
) noexcept {
    bindings_.bind_facts(a, ctx.tx);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::BindIdentity& a,
    const LinkOpCtx& ctx
) noexcept {
    bindings_.bind_identity(a, ctx.tx);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::BindConfig& a,
    const LinkOpCtx& ctx
) noexcept {
    video_.set_key_map(a.conf);
    osd_.bind_rotations(a.osd_rotations);
    if (a.waitmount_exhausted) {
        push(Event::SessionAdvisory{.why = Errc::timeout});
    }
    if (a.cfg != proto::TxSlabId{} && session_.terms().bursts_status) {

        if (const auto word = proto::StatusWord::of(ctx.tx.bytes(a.cfg))) {
            session_.stage(proto::StatusEdit::whole(*word));
        }
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::SetKeyMap& a,
    const LinkOpCtx&
) noexcept {
    video_.set_key_map(a.conf);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::EndLoading& a,
    const LinkOpCtx&
) noexcept {
    if (!loading_.end(a))
        tally_.stale_owner_steps.add();
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::ReadOsdMask&,
    const LinkOpCtx&
) noexcept {
    if (!tenancy_.core().has_value())
        return ILinkEncoder::Outcome::Dropped;
    osd_mask_decoder_.rearm();
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::BindUart& a,
    const LinkOpCtx& ctx
) noexcept {
    bindings_.bind_uart(a, ctx.tx);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::ApplyUart& a,
    const LinkOpCtx&
) noexcept {
    proto::link::SpiFrame frame{wire_.port()};
    (void)uart_.reapply(frame, bindings_.uart(), a.teardown);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(const proto::LinkOp::SaveUpload&, const LinkOpCtx&) noexcept {
    return nvram_.save_upload_counted(save_ctx_()) ? ILinkEncoder::Outcome::Encoded
                                                   : ILinkEncoder::Outcome::Dropped;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::RebootNow& a,
    const LinkOpCtx&
) noexcept {
    switch (reboot_.on_reboot_now(a, reboot_ctx())) {
        case RebootAnswer::After::EndStartAndFail:
            loading_.end(a);
            fail_machine_();
            break;
        case RebootAnswer::After::CountStale:
            tally_.stale_owner_steps.add();
            break;
        case RebootAnswer::After::ReleaseBus:
            release_bus();
            break;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::ApplyCore& a,
    const LinkOpCtx&
) noexcept {
    apply_core_(a);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::AbortSwitch& a,
    const LinkOpCtx&
) noexcept {

    const bool ends_feed = loading_.end_feed(a);

    if (park_.engaged() && names_park_(a.gen)) {
        park_.withdraw();
        witness_.advise(a.gen);
        push(Event::SessionAdvisory{.why = a.why});
        return ILinkEncoder::Outcome::Encoded;
    }
    if (!loading_.starting() || a.gen != loading_.gen()) {

        if (witness_.owes(a.gen) && !names_park_(a.gen)) {
            witness_.advise(a.gen);
            push(Event::SessionAdvisory{.why = a.why});
            return ILinkEncoder::Outcome::Encoded;
        }
        if (!ends_feed)
            tally_.stale_owner_steps.add();
        return ILinkEncoder::Outcome::Encoded;
    }
    loading_.end(a);

    session_.refuse(wire_);
    if (machine_.state() == SessionState::Boot)
        move_machine_(SessionState::Running);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome LinkSession::on(
    const proto::LinkOp::CoreReset& a,
    const LinkOpCtx& ctx
) noexcept {
    const infra::OptRef<cores::Core> current = tenancy_.core();
    if (!current.has_value())
        return ILinkEncoder::Outcome::Dropped;
    const auto pulse = current->reset(a.edge);
    if (!pulse)
        return ILinkEncoder::Outcome::Dropped;
    if (const auto role = current->window_save()) {
        (void)window_jobs_.arm_reset_edge(*role, a.edge);
    }
    if (!*pulse)
        return ILinkEncoder::Outcome::Encoded;
    const auto out = encoder_.on(proto::LinkOp::PulseOption{.bit = **pulse}, ctx, wire_ctx());
    if (out != ILinkEncoder::Outcome::EncodedStatusChange)
        return out;
    tally_.resets_pulsed.add();

    if (cores::host_pulses(
            current->profile().host_bits,
            cores::HostFact::SaveUploadTrigger,
            **pulse
        )) {
        if (auto r = flush_save_upload(); !r) {
            nvram_.count_error();
            log_edge(LogRec::Refusal{r.error().code, r.error().site});
        }
    }
    return out;
}

ILinkEncoder::Outcome LinkSession::misrouted(const proto::LinkOp&, const LinkOpCtx&) noexcept {
    TASTY_SEAT_BODY(LinkSession);
    tally_.link_op_misrouted.add();
    return ILinkEncoder::Outcome::Dropped;
}

static_assert(LinkOpSessionSink<LinkSession>);

template <class A>
void LinkSession::log_edge(const A& alt) noexcept {
    log_lane_.push(alt, log_stamp(log_now()));
}

Ex<std::optional<UiRequest::LoadCore>> LinkSession::boot(const BootArgs& args) {
    TASTY_SEAT_BODY(LinkSession);

    if (!boot_.in_boot_state()) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }

    if (vfs_.has_value())
        publish_fabric_();

    const Ex<LoadRequest> req = boot_.argv_request(args);
    if (!req)
        return std::unexpected(req.error());
    arm_request();

    release_pads_();

    if (!req->path.empty()) {
        UiRequest::LoadCore sw = boot_.program(wire_, *req);
        loading_.arm_at_boot();
        return sw;
    }

    if (standing_ == hal::LinkStanding::StandsBy) {
        loading_.arm_at_boot();
        return std::nullopt;
    }

    publish_fabric_();
    adopt_programmed_core_();

    if (auto r = rows_.rebind_pre_session(
            proto::BindGeneration{kBootGen},
            tenancy_.core(),
            rows_ctx()
        );
        !r) {
        move_machine_(SessionState::Running);
        return std::unexpected(r.error());
    }
    loading_.arm_at_boot();
    return std::nullopt;
}

bool LinkSession::names_park_(proto::BindGeneration g) const noexcept {
    return g.pause_gen() == park_.gen();
}

void LinkSession::apply_core_(const proto::LinkOp::ApplyCore& a) {
    const proto::BindGeneration gen = a.gen;
    witness_.complete();

    const bool at_boot = gen == proto::BindGeneration{kBootGen};
    if (!at_boot && (!park_.parked() || !names_park_(gen))) {
        tally_.stale_owner_steps.add();
        return;
    }
    core_edge_seq_ = core_edge_seq_.next();
    disc_counters_ = {};
    cd_flow_ = {};
    cd_egress_abandons_ = {};

    rows_.disarm_polls(rows_ctx());
    f12_mod_poll_.arm(false, bindings_.generation());

    if (!at_boot)
        park_.release();

    machine_.adopt_tag(a.tag);

    loading_.arm(a);

    if (!a.loaded) {
        refuse_start_(Error{Errc::core_load, ERR_SITE(), 0});
        move_machine_(SessionState::Running);
        return;
    }

    publish_fabric_();
    adopt_programmed_core_();

    bindings_.forget_core();
}

void LinkSession::refuse_start_(const Error& e) noexcept {
    tally_.last_error = e;
    if (!out_.push(proto::LinkEvent::StartRefused{.bind_gen = loading_.gen(), .err = e.code})) {
        tally_.start_refused_drops.add();
    }
}

void LinkSession::adopt_programmed_core_() {

    signals_.clear_signals();
    fenced_signals_.set_core_reset(wire_, false);

    frames_.unbind();
    session_ = proto::link::CoreSession::adopted(
        signals_,
        proto::MemSizeCookie{fabric_.cookie()},
        infra::OptRef{frames_}
    );

    rows_.on_fabric_reprogrammed();
}

Ex<void> LinkSession::perform_session_up_(const SessionUpOrder& up) {
    if (const auto r = raise_session_(up); !r) {

        release_pads_();
        (void)binder_.unbind_session();
        refuse_start_(r.error());
        fail_machine_();
        return r;
    }

    ever_running_ = true;
    loading_.feed(up);
    osd_.on_fabric_reprogrammed();
    move_machine_(SessionState::Running);
    const bool front_end = bindings_.record().identity.policy().front_end;
    cores::CoreInitContext init_ctx{session_, *this, tenancy_.core()};
    const infra::OptRef<cores::Core> current = tenancy_.core();
    (void)run_core_init(
        wire_,
        init_ctx,
        current.has_value() ? current->profile().init_additions
                            : std::span<const cores::CoreInitStep>{}
    );

    (void)osd_.send_rotation(wire_.port());
    rows_.publish_status_word(rows_ctx());
    options_.publish_dip_labels(tenancy_.core(), bindings_.generation());
    options_.publish_dip_choices(tenancy_.core());
    options_.publish_option_table(tenancy_.core());
    osd_mask_decoder_.forget(front_end);
    osd_mask_decoder_.rearm();

    if (osd_mask_cell_)
        osd_mask_cell_->publish(proto::OsdMask{});
    rows_.arm_session_polls(
        front_end,
        tenancy_.core() ? tenancy_.core()->profile().polls
                        : std::span<const proto::user_io::PollShape>{},
        rows_ctx()
    );

    if (frame_lane_.bound())
        frames_.bind(frame_lane_);
    machine_.close(
        Event::CoreLoaded{
            .type = session_.type(),
            .mgl_capable = core_supports_mgl(),
            .front_end = front_end
        },
        ERR_SITE()
    );
    log_edge(LogRec::CoreLoad{ms_of(log_now() - load_start_)});
    return {};
}

Ex<ExitReboot> LinkSession::shutdown() {

    struct PublishOnExit {
        LinkSession* self;

        ~PublishOnExit() { self->publish_diag_final(); }
    } publish_on_exit{this};

    mailbox_.forget();

    const auto d = detach();

    if (tenancy_.drop_owed())
        tenancy_.settle_retire(CoreTenancy::RetireEnd::Exit, tenancy_ctx());

    publish_fabric_();

    release_bus();

    if (fpga_unconfigured() && ever_running_) {
        boot_.hold_core(wire_);
        fail_machine_();
        return ExitReboot::Cold;
    }
    if (!d)
        return std::unexpected(d.error());
    return ExitReboot::None;
}

void LinkSession::hold_core() {
    TASTY_SEAT_BODY(LinkSession);
    boot_.hold_core(wire_);
}

bool LinkSession::save_lane_fio_free() noexcept {
    TASTY_SEAT_BODY(LinkSession);
    return fio_free_();
}

bool LinkSession::settle_save_step(bool fio_free) {
    TASTY_SEAT_BODY(LinkSession);
    return nvram_.settle_step(wire_, fio_free);
}

void LinkSession::release_bus() noexcept {

    wire_.port().deselect();
    fenced_signals_.set_core_reset(wire_, false);
}

void LinkSession::arm_request() {

    machine_.adopt_tag(kUncaused);

    load_start_ = log_now();
}

static_assert(requires(const proto::link::SpiBlockDecoder& d) { d.osd_claims(); });
static_assert(
    cores::CoreProfile{}.block_drain_budget == proto::link::SpiBlockDecoder::kDrainBudget,
    "the generic profile's drain bound is stock's four-iteration loop"
);

void LinkSession::drop_routes_() noexcept {

    frames_.unbind();
    frame_lane_.unbind();
    osd_.bind_frames({});
    video_.bind_frames({});
    disks_.bind_frames({});
    encoder_.drop_pads();
    osd_.bind_rows(Carrier::Spi);
    rows_.bind_status_route(Carrier::Spi, proto::BuildGeneration{});
    rows_.bind_events_route(Carrier::Spi);
    rows_.bind_block_poll(proto::link::BlockPollRoute::Spi);
    held_.bind_downloads(Carrier::Spi);
    slot_bindings_.slots().bind_doors(proto::BuildGeneration{});
}

void LinkSession::release_pads_() noexcept {
    encoder_.drop_pads();
}

Ex<void> LinkSession::detach() {

    const LogInstant t0 = log_now();
    drop_image_window();

    session_.abandon_configure(wire_);

    held_.cut_all(transfer_ctx());

    wire_.abandon();

    slot_bindings_.drop_bindings();

    drop_routes_();

    if (auto r = binder_.unbind_session(); !r)
        return r;

    slot_bindings_.note_drop_park(mount_ctx());

    tenancy_.drop(wire_, t0, slot_bindings_.channel_borrows(), tenancy_ctx());
    slot_bindings_.forget_channel_borrows();

    slot_bindings_.install_completions({});
    tenancy_.settle_retire(CoreTenancy::RetireEnd::Poll, tenancy_ctx());

    session_ = proto::link::CoreSession::detached(signals_, infra::OptRef{frames_});
    return {};
}

void LinkSession::seal_boot_pump() noexcept {
    disks_.seal_boot_pump();
}

void LinkSession::settle_boot_slot_mount() noexcept {
    slot_bindings_.settle_slot_mount(tenancy_.core(), mount_ctx());
}

void LinkSession::reap_storage() noexcept {
    TASTY_SEAT_BODY(LinkSession);

    slot_bindings_.install_completions(tenancy_.core());
    tenancy_.settle_retire(CoreTenancy::RetireEnd::Round, tenancy_ctx());
    slot_bindings_.settle(tenancy_.core(), mount_ctx());
    settle_doors_();
}

bool LinkSession::save_window_due() const noexcept {
    return leaving_.holding()
        || wire_.line().uploading()
        || (saves_.window_owed() && !wire_.line().downloading());
}

bool LinkSession::keeps_first(const proto::LinkOp& op) noexcept {
    TASTY_SEAT_BODY(LinkSession);
    KeptOp kept;
    bool held = false;
    switch (infra::dispatch<KeptOpRoutes>(op, kept)) {
        case KeptFor::End:
            held = begin_leaving_();
            break;
        case KeptFor::Restart:
            held = begin_restart_();
            break;
        case KeptFor::Nothing:
            break;
    }
    if (held)
        return true;
    proto::link::BlockSlots& slots = slot_bindings_.slots();
    return slots.doors_bound() && !slots.quiet(moved_slots(op, has_save_channel_()));
}

bool LinkSession::has_save_channel_() noexcept {
    const infra::OptRef<cores::Core> current = tenancy_.core();
    return current.has_value() && current->save_channel().has_value();
}

void LinkSession::settle_doors_() noexcept {
    log_doors_();
    if (reboot_.rebooting() || (held_.load_open() && has_save_channel_()))
        return;
    slot_bindings_.show_doors(tenancy_.core());
}

void LinkSession::log_doors_() noexcept {
    const proto::link::BlockSlots& slots = slot_bindings_.slots();
    if (const infra::Tally now = slots.door_expiries(); now != door_expiries_) {
        door_expiries_ = now;
        log_edge(LogRec::Refusal{Errc::timeout, ERR_SITE()});
    }
    if (const infra::Tally now = slots.open_door_moves(); now != open_door_moves_) {
        open_door_moves_ = now;
        log_edge(LogRec::Refusal{Errc::contract, ERR_SITE()});
    }
}

bool LinkSession::begin_leaving_() noexcept {
    if (!core_ready_ || loading_.starting() || leaving_.done())
        return false;
    if (leaving_.holding())
        return true;
    if (!disks_.order_leaving())
        return false;
    session_.abandon_configure(wire_);
    held_.cut_all(transfer_ctx());
    wire_.abandon();
    leaving_.begin(clock());
    return true;
}

bool LinkSession::begin_restart_() noexcept {
    if (leaving_.done()) {
        leaving_.clear();
        return false;
    }
    if (!core_ready_ || loading_.starting())
        return false;
    if (leaving_.holding())
        return true;
    if (!disks_.order_restarting())
        return false;
    leaving_.begin(clock());
    return true;
}

void LinkSession::settle_leaving_() noexcept {
    if (!leaving_.holding() || !leaving_.settle(disks_.leaving_owed(), clock()))
        return;
    tally_.leaving_expiries.add();
    log_edge(LogRec::Refusal{Errc::timeout, ERR_SITE()});
}

bool LinkSession::service_image_() noexcept {
    using LineWindow = proto::link::LinkLine::Window;
    proto::link::LinkLine& line = wire_.line();
    const bool has_wire = line.window() == LineWindow::DiskImage;
    if (!disks_.image_waits()) {
        if (has_wire)
            drop_image_window();
        return false;
    }
    if (!has_wire) {
        if (line.busy()
            || frames_.busy()
            || !frames_.drained()
            || !line.claim(LineWindow::DiskImage))
            return false;
    }
    disks_.play_image(wire_.port());
    return true;
}

void LinkSession::drop_image_window() noexcept {
    TASTY_SEAT_BODY(LinkSession);
    if (wire_.line().window() != proto::link::LinkLine::Window::DiskImage)
        return;
    wire_.port().deselect();
    disks_.restart_image();
    wire_.line().release(proto::link::LinkLine::Window::DiskImage);
}

bool LinkSession::doors_owe_() noexcept {
    const bool owed = !slot_bindings_.slots().quiet(proto::BlockSlotMask::every());
    log_doors_();
    return owed;
}

bool LinkSession::settle_leaving_step() {
    TASTY_SEAT_BODY(LinkSession);
    if (!begin_leaving_())
        return doors_owe_();
    settle_leaving_();
    if (!leaving_.holding())
        return doors_owe_();
    settle_frames();
    if (service_image_())
        return true;
    if (!wire_.line().busy() && !frames_.busy()) {
        if (const auto core = tenancy_.core())
            if (const auto kick = core->sector_kick())
                kick->service_kick(wire_);
    }

    (void)disks_.take_round_words();
    return true;
}

void LinkSession::service_saves(proto::FioWordCount budget_words) noexcept {
    TASTY_SEAT_BODY(LinkSession);
    const std::uint32_t drops = saves_.liveness_drops();
    saves_.service_rt(wire_, budget_words, fio_free_());
    if (saves_.liveness_drops() != drops)
        log_edge(LogRec::Refusal{Errc::timeout, ERR_SITE()});
}

void LinkSession::gather_diag(DiagCounters& out) const noexcept {
    LinkCondition cond;
    cond.live = session_live();
    cond.parked = park_.parked();
    cond.loading = loading_.phase();
    out.link = cond;
    out.core_shutdowns = tenancy_.tally().core_shutdowns;
    out.stage_status_change = rows_.status_decoder().last().nibble();
    out.status_reply_refusals = rows_.status_decoder().flush_refusals();
    out.status_off_link = !link_carries(rows_.status_route());
    out.status_snapshot_adopts = rows_.snapshot_status_source().adopted();
    out.status_snapshot_stale = rows_.snapshot_status_source().stale();
    out.prefetch_park_timeouts = infra::Tally{slot_bindings_.tally().prefetch_park_timeouts};
    out.stale_owner_steps = tally_.stale_owner_steps;
    out.start_answer_drops = start_answer_drops();
    out.core_abandons = tenancy_.tally().core_abandons;
    out.info_poll_pushes = rows_.info_poll().pushes();
    out.fed_refusals = binder_.fed_refusals();
    out.osd_page_rows_link = osd_.page_rows_sent();
    out.osd_status_rows_link = osd_.status_rows_sent();

    out.disc_sync_decompress = disc_counters_.sync_decompress;
    out.disc_park_timeouts = disc_counters_.park_timeouts;
    out.disc_prefetch_refusals = disc_counters_.prefetch_refusals;
    out.cd_flow_waits = cd_flow_.waits;
    out.cd_cdda_sectors = cd_flow_.cdda_sectors;
    out.cd_data_sectors = cd_flow_.data_sectors;
    out.cd_idle_ticks = cd_flow_.idle_ticks;
    out.cd_gated_ticks = cd_flow_.gated_ticks;
    out.cd_drive_state = cd_flow_.drive_state;
    out.cd_drive_track = cd_flow_.drive_track.v;

    out.cd_drive_lba = cd_flow_.drive_lba.v;
    out.cd_drive_audio_lba = cd_flow_.drive_audio_lba.v;
    out.cd_drive_is_data = cd_flow_.drive_is_data;
    out.cd_substitutes = cd_flow_.substitutes;
    out.cd_subcode_substitutes = cd_flow_.subcode_substitutes;
    out.cd_not_resident = cd_flow_.not_resident;
    out.cd_busy_ticks = cd_flow_.busy_ticks;
    out.cd_egress_abandons = cd_egress_abandons_;
    out.last_error_code = errc_code(tally_.last_error.code);
    out.last_error_site = tally_.last_error.site;

    out.last_error_detail = tally_.last_error.detail;

    out.file_tx_count = infra::Tally{held_.tally().downloads_closed};
    out.open_saves_mounted = infra::Tally{held_.tally().open_saves_mounted};
    out.open_save_refusals = infra::Tally{held_.tally().open_save_refusals};
    out.off_link_op_refusals = tally_.off_link_op_refusals;
    out.off_link_op_overflows = tally_.off_link_op_overflows;
    out.off_link_windows = held_.tally().off_link_windows;
    out.off_link_cuts = held_.tally().off_link_cuts;
    out.off_link_refusals = held_.tally().off_link_refusals;
    out.session_refused_edges = machine_.refused_edges();
    out.core_refused_steps = session_.refused_steps();
    out.whole_refusals = held_.tally().whole_refusals;
    out.whole_load_rounds = held_.tally().whole_load_rounds;
    out.whole_load_contended = held_.tally().whole_load_contended;
    out.late_closes = held_.tally().late_closes;
    const proto::FioIndexByte download = held_.last_download().value_or(proto::FioIndexByte{});
    out.file_tx_bytes = held_.last_tx_bytes();

    out.file_tx_index = proto::WideIoIndex::of(download);

    const proto::link::SpiBlockDecoder::Counters& bc = rows_.block_decoder().counters();
    out.blk_rounds = bc.passes;
    out.blk_served = bc.served;
    out.blk_errors = bc.errors;
    out.blk_err_code = bc.err_code;
    const proto::link::BlockSlots::Diagnostics& bd = slot_bindings_.slots().diagnostics();
    const proto::link::DecodeCounters& dc = slot_bindings_.slots().block_poll().diagnostics();
    out.blk_blocks = bd.blocks_served;
    out.blk_oversize = dc.oversize_requests;
    out.blk_unencodable = bd.unencodable_announce;
    out.blk_blank_filled = bd.blank_filled;
    out.blk_write_failures = bd.write_failures;
    out.blk_stock = dc.stock_requests;
    out.blk_config = dc.config_requests;
    out.blk_discarded = bd.discarded_writes;
    out.blk_deferred = bc.deferred;
    out.blk_expired = bd.answer_expiries;
    out.blk_pf_expired = bd.prefetch_expiries;
    out.blk_staging_expired = bd.staging_expiries;
    out.blk_stale = bd.stale_completions;
}

void LinkSession::publish_diag_record() noexcept {
    DiagCounters d{};
    gather_diag(d);
    diag_.publish(d);
}

void LinkSession::publish_diag() noexcept {
    if (diag_ask_ && !diag_ask_seen_.take_if_changed(*diag_ask_))
        return;
    publish_diag_record();
}

void LinkSession::publish_diag_final() noexcept {
    publish_diag_record();
}

void LinkSession::poll_osd_mask() {
    TASTY_SEAT_BODY(LinkSession);

    if (reboot_.rebooting())
        return;

    if (loading_.starting() || park_.engaged())
        return;
    if (const std::optional<bool> edge = rows_.latch_osd_edge())
        on_osd_visibility_edge(*edge);
    if (const std::optional<proto::OsdMask> landed = osd_mask_decoder_.service(wire_.port())) {
        if (osd_mask_cell_)
            osd_mask_cell_->publish(*landed);
    }
}

bool LinkSession::osd_focused() const noexcept {
    TASTY_SEAT_BODY(LinkSession);
    return osd_.has_focus();
}

void LinkSession::on_osd_visibility_edge(bool visible) {
    if (auto r = flush_save_upload(); !r) {
        nvram_.count_error();
        log_edge(LogRec::Refusal{r.error().code, r.error().site});
    }
    const infra::OptRef<cores::Core> current = tenancy_.core();
    if (visible && current.has_value()) {
        if (const auto role = current->window_save()) {
            (void)window_jobs_.arm_osd_open(*role);
        }
        if (const auto moved = current->osd_opened(wire_); !moved) {
            log_edge(LogRec::Refusal{moved.error().code, moved.error().site});
        } else if (*moved == cores::RowsMoved::Yes) {
            options_.publish_option_table(current);
        }
    }
    if (visible || !current.has_value())
        return;

    tally_.osd_close_hooks.add();
    if (auto r = current->osd_closed(); !r) {
        log_edge(LogRec::Refusal{r.error().code, r.error().site});
    }
}

Ex<void> LinkSession::raise_session_(const SessionUpOrder& up) {
    const std::string_view name = conf_str_name();

    const std::string_view eff = effective_name(name, bindings_.facts());

    if (session_.terms().sends_preamble) {

        if (auto r = session_.load_saved_config(wire_); !r)
            return r;

        if (auto r = session_.send_rtc_image(wire_, up.rtc()); !r)
            return r;
    }

    slot_bindings_.bind_core_roles(tenancy_.core());

    if (tenancy_.core().has_value()) {
        rows_.bind_block_drain(tenancy_.core());
        std::array<reactor::LinkDecoderDecl, kMaxServices> rows{};
        if (auto r = binder_.bind_session(
                rows_.census_rows(rows, tenancy_.core(), rows_ctx()),
                tenancy_.core()
            );
            !r) {
            return r;
        }
    } else if (auto r = rows_.rebind_census({}, tenancy_.core(), rows_ctx()); !r) {
        return r;
    }

    if (session_.terms().releases_reset) {
        if (auto r = up.holds_reset() ? session_.run_held(wire_) : session_.release_reset(wire_);
            !r)
            return r;
    }

    {

        uart_.bind_identity(CoreNames{eff, name});

        proto::link::SpiFrame frame{wire_.port()};
        (void)uart_.load_for_core(frame, bindings_.uart());
    }

    f12_mod_poll_.arm(true, bindings_.generation());
    f12_mod_poll_.start_beat(wire_);
    return {};
}

bool LinkSession::session_live() const noexcept {
    TASTY_SEAT_BODY(LinkSession);
    return session_live_();
}

bool LinkSession::options_push_save_bytes(const CoreOptionCells::SaveAnswer& a) noexcept {
    TASTY_SEAT_BODY(LinkSession);

    return out_.push(
        proto::LinkEvent::SaveBytes{
            .which = a.which,
            .status = a.status,
            .rel_path = a.rel_path,
            .payload = a.payload,
            .tag = a.tag
        }
    );
}

Ex<proto::RxSlabId> LinkSession::options_intern_save_bytes(
    std::span<const std::uint8_t> bytes
) noexcept {
    TASTY_SEAT_BODY(LinkSession);
    return out_.intern<proto::LinkEvent::SaveBytes>(bytes);
}

bool LinkSession::reboot_push_quiesced(proto::RebootSeq seq) noexcept {
    TASTY_SEAT_BODY(LinkSession);
    return out_.push(proto::LinkEvent::RebootQuiesced{.seq = seq});
}

NvramUpload::SaveCtx LinkSession::save_ctx_() noexcept {
    const infra::OptRef<cores::Core> core = tenancy_.core();
    return NvramUpload::SaveCtx{
        .core = core,
        .fenced = core.has_value() && held_.save_pull_fenced(tenancy_.core(), wire_.line()),
        .folder = folders_of(bindings_.record().identity).save
    };
}

bool LinkSession::fio_free_() noexcept {
    return !wire_.line().downloading() && wire_.queue_idle();
}

void LinkSession::fail_machine_() noexcept {
    if (machine_.state() != SessionState::Failed)
        move_machine_(SessionState::Failed);
}

void LinkSession::move_machine_(SessionState to) noexcept {
    (void)machine_.transition(to);
    publish_level_();
}

void LinkSession::publish_level_() noexcept {
    session_level_.publish(
        SessionLevel{
            .state = machine_.state(),
            .ever_ran = ever_running_,
            .lane_stalled = frame_stall_.stalled()
        }
    );
}

void LinkSession::settle_frames() noexcept {
    frames_.settle(park_.asked());
    if (frame_stall_.look(frames_.busy(), frames_.ticket(), clock()))
        publish_level_();
}

}
