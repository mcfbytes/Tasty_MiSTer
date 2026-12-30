// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/autosave_cells.h"
#include "app/bind_tail.h"
#include "app/board_ops.h"
#include "app/board_reboot.h"
#include "app/boot_restore.h"
#include "app/boot_start.h"
#include "app/card_check.h"
#include "app/card_desk.h"
#include "app/cheat_catalog_cell.h"
#include "app/companion_slot.h"
#include "app/lw_reach.h"
#include "app/lw_stage_endpoint.h"
#include "app/stage_grant.h"
#include "app/stage_route.h"
#include "app/sidecar_slot.h"
#include "app/start_chain.h"
#include "app/start_file.h"
#include "app/config_saves.h"
#include "app/ui_admission.h"
#include "app/content_owed.h"
#include "app/content_pick.h"
#include "app/core_builder.h"
#include "app/core_loading.h"
#include "app/core_switch.h"
#include "app/fabric_state.h"
#include "app/fallback_reason.h"
#include "app/identity_record.h"
#include "app/core_ini.h"
#include "app/ini_parse.h"
#include "app/input/held_keys_cell.h"
#include "app/ladder_cell.h"
#include "app/ladder_host_adapter.h"
#include "app/launcher_latch.h"
#include "app/link_rx_channel.h"
#include "app/manifest_ladder.h"
#include "app/machine_servant.h"
#include "app/mount_ask.h"
#include "app/mount_queue.h"
#include "app/mount_status_cell.h"
#include "app/nic_setup_watch.h"
#include "app/option_cell.h"
#include "app/config_value_cell.h"
#include "svc/nic_card_setup.h"
#include "svc/nic_control.h"
#include "app/rtc_cadence.h"
#include "app/negotiated_core.h"
#include "app/owner_cells.h"
#include "app/owner_io.h"
#include "app/owner_ladder.h"
#include "app/owner_tally.h"
#include "app/readiness_watch.h"
#include "app/load_belt.h"
#include "app/main_pass.h"
#include "app/servant_gens.h"
#include "app/save_extent_cell.h"
#include "app/save_load_cell.h"
#include "app/save_owner_mounts.h"
#include "app/servant_mounts.h"
#include "app/servant_save_hold.h"
#include "app/session_level.h"
#include "app/services_view.h"
#include "app/slot_occupancy.h"
#include "app/slot_shelf.h"
#include "app/bootcore_owner.h"
#include "app/display_id.h"
#include "app/load_choice_ask.h"
#include "app/manifest_cell.h"
#include "app/uart_view.h"
#include "app/settings_writer.h"
#include "app/host_settings_desk.h"
#include "app/live_apply.h"
#include "app/save_state_attach.h"
#include "app/save_state_facts.h"
#include "app/recents/ui_write_marks.h"
#include "app/save_stage_director.h"
#include "app/script_runner.h"
#include "app/stdout_router.h"
#include "app/osd_grant.h"
#include "app/osd_route.h"
#include "app/sys_grant.h"
#include "app/sys_route.h"
#include "app/sector_route.h"
#include "app/switch_phase.h"
#include "app/ui_request_ring.h"
#include "cores/boot_ladder.h"
#include "cores/card_row.h"
#include "cores/companion_load.h"
#include "cores/game_mark.h"
#include "cores/host_policy.h"
#include "cores/save_owners.h"
#include "cores/servant_settled.h"
#include "app/log_lane.h"
#include "infra/opt_ref.h"
#include "app/cmos_keeper.h"
#include "app/reload_hold.h"
#include "hal/link_standing.h"
#include "hal/link_lender.h"
#include "hal/ocram_node.h"
#include "hal/ocram_presence.h"
#include "hal/pin_levels.h"
#include "hal/thread_map.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_set.h"
#include "infra/tally.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/pause_latches.h"
#include "infra/xthread/wake_flag.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "os/delay.h"
#include "proto/link_op.h"
#include "proto/reset_edge.h"
#include "proto/status_cell.h"
#include "proto/status_word.h"
#include "svc/card_writer.h"
#include "svc/disc/disc_read_service.h"
#include "svc/mount_refusal.h"

namespace mister::app {

struct RunPolicy;

class SessionOwner {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct CrossingGrants {
        LinkTxChannel<SeatTag::Main>& inbox;
        LinkRxChannel<SeatTag::Main>& rx;

        EventQueue<SeatTag::Main>& owner_events;

        xthread::WakeRef<SeatTag::Main> main_wake;

        infra::OptRef<const os::EpollSet> main_doorbells{};

        xthread::WakeRef<SeatTag::Io> io_wake;

        xthread::PauseLatches& pauses;

        OwnerCells& cells;
    };

    struct BoardGrants {

        BoardOps ops{};
        infra::OptRef<hal::IBootHandoff> boot_handoff{};
        BitstreamProgrammer& programmer;

        FabricCell& fabric_cell;
        hal::FpgaAperture aperture{};

        hal::OcramNode ocram_window{};
        infra::OptRef<hal::IOcramPlatform> ocram_platform{};
        infra::OptRef<hal::ocram::Window> ocram_mapped{};
        infra::OptRef<os::IDelay> ocram_delay{};
        const hal::PinLevelCell& pin_levels;

        const os::IClock& clock;

        hal::LinkStanding link_standing = hal::LinkStanding::Live;

        proto::LinkOp::TeardownPicture teardown_picture = proto::LinkOp::TeardownPicture::Leave;

        infra::OptRef<hal::ILinkLender> link_lender{};

        infra::OptRef<ILwReach> lw_reach{};
    };

    struct StorageGrants {
        const svc::Vfs& vfs;
        const ILoadWindowMap<seat_owner::Main>& window_map;

        const proto::StatusCell& status_cell;
        const MountStatusCell& mount_status_cell;
        const SaveExtentCell& save_extent_cell;
        const SaveLoadCell& save_load_cell;

        const cores::RemountCell& remount_cell;
        const cores::MountReadsCell& mount_reads_cell;
        const svc::MountRefusalCell& mount_refusal_cell;
        const FileTxLevelCell& file_tx_level_cell;
        const SessionLevelCell& session_level_cell;

        SaveStateAttach::AskInbox& save_state_asks;
        const SaveStateFactsCell& save_state_facts;
        SaveStageDirector::Ends save_stages;
        const recents::UiWriteMarks& ui_write_marks;

        infra::OptRef<const svc::disc::DiscReadService::GeomCell> disc_geometry{};
    };

    struct ServiceGrants {
        ConfigCell& config_cell;

        IniCell& ini_cell;

        VideoIniCell& video_ini_cell;
        IniProblemsCell& ini_problems_cell;

        const CoreModeCell& core_mode_cell;

        IdentityRecordCell& identity_record_cell;
        ConfStrCell& conf_str_cell;
        CheatCatalogCell& cheat_catalog_cell;
        LadderStateCell& ladder_cell;
        const OptionCell& option_cell;
        infra::OptRef<launcher::LauncherDemandCell> launcher_demand{};
        std::optional<xthread::WakeRef<SeatTag::Launcher>> launcher_wake{};

        bool stdout_routing = false;

        const OsdMaskCell& osd_mask_cell;
        const MenuFocusCell& menu_focus_cell;

        const ConfigValueCell& config_value_cell;

        ShareGrantCell& share_grant;

        infra::OptRef<svc::NicControlInbox> nic{};

        infra::OptRef<svc::NicCardSetupCell> nic_setup{};
        MainLogLane& log_lane;

        pcm::CompanionHost::Binds& companion_binds;

        const cores::ServantSettledCell& servant_settled;

        const cores::SaveOwnersCell& save_owners;

        ServicesViewCell& services_view;

        HostSettingsPaths host_paths{};

        CardCheckPaths card_check{};

        SlotOccupancyCell& slot_occupancy;

        BootcoreCell& bootcore;
        const DisplayIdCell& display_id;
        LoadChoiceCell& load_choice;
        UartViewCell& uart_view;

        ManifestCell& manifest;

        svc::input::InputRulesCell& input_rules;

        infra::OptRef<const input::HeldKeysCell> held_keys{};
    };

    struct FactoryGrants {
        CoreBay& bay;
        const BayReleasesCell& bay_releases;
        const CoreTerms& core_terms;
        infra::OptRef<hal::IDoorbellSource> doorbell_source{};

        CoreBuilder::SectorCells sectors;

        std::optional<CoreBuilder::EvtCells> evts{};
        CoreBuilder::OsdCells osds;
        CoreBuilder::SysCells sys;
        CoreBuilder::PadCells pads;
        std::optional<CoreBuilder::DiskCells> disks{};
    };

    struct Link {
        CrossingGrants crossings;
        BoardGrants board;
        StorageGrants storage;
        ServiceGrants services;
        FactoryGrants factory;
    };

    SessionOwner(SwitchPark& park, const Link& link) noexcept;
    SessionOwner(const SessionOwner&) = delete;
    SessionOwner& operator=(const SessionOwner&) = delete;

    [[nodiscard]] const ReadinessWatch& readiness() const noexcept { return readiness_; }

    [[nodiscard]] const CoreSwitch& core_switch() const noexcept { return switch_; }

    [[nodiscard]] const NegotiatedCore& negotiated() const noexcept { return negotiated_; }

    [[nodiscard]] const MountQueue& mounts() const noexcept { return mounts_; }

    [[nodiscard]] const ContentPick& content() const noexcept { return content_; }

    [[nodiscard]] const BoardReboot& board_reboot() const noexcept { return reboot_; }

    [[nodiscard]] Ex<void> reset_board(bool cold);

    [[nodiscard]] infra::OptRef<ISleeper> sleeper() const noexcept { return ops_.sleeper; }

    static constexpr std::chrono::milliseconds kStartBoundMs{5000};

    bool set_front_end_image(std::string_view rel) noexcept { return front_end_image_.assign(rel); }

    using RememberedFiles = MountQueue::RememberedFiles;

    void apply_run_policy(const RunPolicy& policy) noexcept;

    static constexpr std::string_view kReplaySeedName = "seed.sav";

    void set_boot_cookie(proto::MemSizeCookie c);

    void start_boot(const BootStart& start);

    void serve_pauses(infra::SeatSet live) noexcept;

    void enable_stdout_routing(std::optional<StdoutPaths> paths = std::nullopt) noexcept {
        stdout_armed_ = true;
        if (paths)
            stdout_router_.set_paths(*paths);
    }

    [[nodiscard]] Ex<void> silence_stdout_for_boot();

    void on_seats_live() noexcept;

    unsigned tick();

    [[nodiscard]] infra::ParkTimeout wake_hint_ms(infra::ParkTimeout floor_ms) const noexcept;

    [[nodiscard]] bool program_owed() const noexcept;

    [[nodiscard]] bool rung_pending() const noexcept;

    [[nodiscard]] bool scanout_unread() const noexcept;

    void on(const UiRequest::LoadCore& req, const UiRequest::Head& head);

    template <SinkRouted A>
    void on(const A& req, const UiRequest::Head& head);
    void on(const UiRequest::LoadCoreConfig& req, const UiRequest::Head& head);
    void on(const UiRequest::LoadFile& req, const UiRequest::Head& head);
    void on(const UiRequest::MountImage& req, const UiRequest::Head& head);
    void on(const UiRequest::UnmountImage& req, const UiRequest::Head& head);
    void on(const UiRequest::ResetCore& req, const UiRequest::Head& head);
    void on(const UiRequest::Reboot& req, const UiRequest::Head& head);
    void on(const UiRequest::LoadFileByDigit& req, const UiRequest::Head& head);
    void on(const UiRequest::LoadRamImage& req, const UiRequest::Head& head);
    void on(const UiRequest::SdramDetected& req, const UiRequest::Head& head);
    void on(const UiRequest::SwitchIni& req, const UiRequest::Head& head);
    void on(const UiRequest::SetIniKey& req, const UiRequest::Head& head);

    void on(const UiRequest::Rescue& req, const UiRequest::Head& head);

    void on(const UiRequest::SetNicLink& req, const UiRequest::Head& head);

    void on(const UiRequest::SetUart& req, const UiRequest::Head& head);
    void on(const UiRequest::MglOptions& req, const UiRequest::Head& head);
    void misrouted(const UiRequest& m) noexcept;

    void on(const proto::LinkEvent::ReadyEdge& e) noexcept;
    void on(const proto::LinkEvent::BlockRequest& e) noexcept;
    void on(const proto::LinkEvent::IdentityMatched& e) noexcept;
    void on(const proto::LinkEvent::IdentityMismatch& e) noexcept;
    void on(const proto::LinkEvent::ConfStr& e);
    void on(const proto::LinkEvent::SaveBytes& e);
    void on(const proto::LinkEvent::CoreMade& e) noexcept;
    void on(const proto::LinkEvent::StartRefused& e) noexcept;
    void on(const proto::LinkEvent::RebootQuiesced& e);

    void on(const proto::LinkEvent::PolledWord& w) noexcept;
    void misrouted(const proto::LinkEvent& m) noexcept;

    [[nodiscard]] LinkRxChannel<SeatTag::Main>& rx() noexcept { return rx_; }

    [[nodiscard]] const LinkRxChannel<SeatTag::Main>& rx() const noexcept { return rx_; }

    [[nodiscard]] ConfigCell& config_cell() noexcept { return ini_.cell(); }

    [[nodiscard]] UiRequestRing& ui_requests() noexcept { return cells_.ui_requests; }

    [[nodiscard]] bool park_acks_empty() const noexcept { return !switch_.receipt_owed(); }

    [[nodiscard]] bool boot_config_parsed() const noexcept { return ini_.boot_parsed(); }

    [[nodiscard]] const std::string& boot_handoff() const noexcept { return ini_.boot_handoff(); }

    [[nodiscard]] infra::OptRef<const launcher::LauncherProfile> launcher() const noexcept;

    void retire_lw_at_exit() noexcept;

    [[nodiscard]] const CoreBuilder& core_builder() const noexcept { return builder_; }

    [[nodiscard]] const LadderStateCell& ladder_cell() const noexcept { return ladder_.cell(); }

    [[nodiscard]] const OwnerTally& tally() const noexcept { return io_.tally; }

    void order_exit_commits() noexcept;

    [[nodiscard]] bool exit_waits_for_save();

    [[nodiscard]] bool reboot_owed() const noexcept;

    [[nodiscard]] bool restart_due() const noexcept;

    [[nodiscard]] bool exit_waits() const noexcept;
    [[nodiscard]] bool hold_exit() noexcept;

    [[nodiscard]] const phase::SwitchPhase& switch_phase() const noexcept { return phase_; }

private:
    friend struct SessionOwnerTestAccess;
    friend struct SessionOwnerTestDrive;
    using Wait = LoadBelt::Wait;

    void plan_walk_(const LadderHostAdapter::WalkAsk& ask);

    [[nodiscard]] LadderHostAdapter ladder_acts_(
        const LadderHostAdapter::BeltFacts& belt = {}
    ) noexcept;

    void step_belt_();
    void step_held_(RungSlot slot);
    [[nodiscard]] Wait held_wait_(RungSlot slot) const noexcept;
    [[nodiscard]] Wait rung_wait_() const noexcept;
    [[nodiscard]] LoadBelt::Closed step_role_(RungSlot slot);

    void apply_closed_(LoadBelt::Closed closed);
    void content_loaded_();
    void window_landed_(const LoadBelt::Landed& file);
    void content_failed_(Errc why);
    void rest_ended_();
    void addons_closed_();
    void last_piece_sent_(FileTxPieces& pieces);
    void manifest_failed_(Errc why);
    void manifest_done_();

    void offer_(BeltOrders&& orders);

    [[nodiscard]] MountQueue::Lends mount_lends_(LadderHostAdapter& acts) noexcept;
    void step_save_mount_();

    void order_due_load_(const MountQueue::LoadDue& due);
    [[nodiscard]] bool arm_loader_(const ContentRequest& req, const SaveRef& save);
    void perform_content_(const ContentRequest& req);
    void launch_content_(const ContentRequest& cr);

    [[nodiscard]] bool content_tx_live_() const noexcept;

    void refuse_busy_(UiRequest::Kind asked, CorrelationTag tag) noexcept;
    [[nodiscard]] bool arm_open_save_(
        const ContentRequest& cr,
        UiRequest::SaveChoice choice,
        CorrelationTag tag
    );

    [[nodiscard]] ContentPick::Around around_() const noexcept;
    [[nodiscard]] ContentPick::After order_attached_(const PickedLoad& load);
    [[nodiscard]] ContentPick::After order_row_content_(
        const ContentRequest& cr,
        bool opensave,
        UiRequest::SaveChoice choice,
        CorrelationTag tag
    );

    void finish_pick_(UiRequest::Kind asked, CorrelationTag tag, ContentPick::Out&& out);
    void run_load_(const PickedLoad& load);

    void run_attached_(const PickedLoad& load);
    void after_content_(ContentPick::After&& after);

    void record_game_(std::string_view path, svc::Crc32 key, const cores::GameMark& mark);

    void hold_slot_(proto::FileRowId row, SlotSource source, std::string_view path);
    void stage_choice_(const UiRequest::LoadFile& req, CorrelationTag tag) noexcept;

    [[nodiscard]] bool answer_choice_(UiRequest::Kind asked, CorrelationTag tag) noexcept;
    void publish_refusal(UiRequest::Kind which, Errc code, CorrelationTag tag) noexcept;
    void publish_done(UiRequest::Kind which, CorrelationTag tag) noexcept;
    void refuse_file_ask(UiRequest::Kind asked, CorrelationTag tag, Errc code) noexcept;
    [[nodiscard]] std::optional<proto::ActKey> attach_row_savestates(
        bool opensave,
        std::string_view rom
    );
    void hold_for_savestates(const PickedLoad& load, proto::ActKey gen, os::Deadline due);
    void begin_companion(std::string_view path);

    void follow_content_(std::string_view path, proto::WideIoIndex index);

    [[nodiscard]] CoreSwitch::Gate read_switch_gate_() const noexcept;

    [[nodiscard]] CoreSwitch::Asked ask_switch_(
        const UiRequest::LoadCore& req,
        CorrelationTag tag,
        CoreSwitch::Screen screen = CoreSwitch::Screen::Black
    );

    [[nodiscard]] bool load_core_(const UiRequest::LoadCore& req, CorrelationTag tag);

    void tell_refused_ask_(const UiRequest::LoadCore& req, CoreSwitch::Asked asked) noexcept;

    [[nodiscard]] bool retry_held_load_();
    void switch_minted_(const UiRequest::LoadCore& req) noexcept;
    void drop_core_acts_();
    void forget_core_for_switch_() noexcept;

    [[nodiscard]] proto::LinkOp::TeardownPicture picture_to_leave_() const noexcept;

    void programmed_(bool ok, const UiRequest::LoadCore& up);
    void pause_wedged_() noexcept;

    [[nodiscard]] bool ask_recovery_switch_();

    void parkless_teardown_();

    [[nodiscard]] bool launcher_swap_held_() const noexcept;
    [[nodiscard]] bool launcher_swap_room_() const noexcept;

    void run_card_row_(const cores::CardRow& row);
    [[nodiscard]] bool order_reset_(
        const proto::LinkOp::CoreReset& op,
        CorrelationTag tag
    ) noexcept;
    void restart_serial_();
    [[nodiscard]] std::optional<PathText> open_save_path_(
        std::string_view rom,
        UiRequest::SaveChoice choice
    );
    [[nodiscard]] bool prime_replay_save_(std::string_view path, bool seeded);
    void step_ladder_();
    void step_servants_();

    void reset_machine_();
    void post_landing_();
    void end_landing_(bool served);
    void step_servant_gate_();
    void unload_row_(proto::IoIndex index, CorrelationTag tag);
    void empty_bay_(proto::IoIndex index);
    [[nodiscard]] const cores::HostPolicy& host_policy_() const noexcept;
    void bios_missing_();
    void finish_ladder_(const OwnerLadder::Ended& end);
    void arm_next_mount_();
    void drop_ladder_();
    void note_memsz_(const UiRequest::LoadCore& req) noexcept;
    [[nodiscard]] bool link_stands_by_() const noexcept;

    struct LendAnswer {
        enum class Kind : std::uint8_t { Lent, Pending, Refused };
        Kind kind = Kind::Lent;
        Errc why = Errc::link_absent;
    };

    [[nodiscard]] LendAnswer rearm_link_(proto::BindGeneration gen) noexcept;

    struct LendWait {
        proto::BindGeneration gen;
        os::Deadline bound;
        std::optional<CoreSwitch::Barrier> barrier;
        CoreSwitch::StepArg arg;
    };

    void resume_lend_wait_();
    void settle_program_(const CoreSwitch::Barrier& b, LendAnswer lend, bool fire_edge);
    void finish_boot_start_(const CoreSwitch::StepArg& arg, LendAnswer lend);
    void end_boot_unlinked_(Errc why = Errc::link_absent) noexcept;
    void release_and_await_identity_(proto::BindGeneration gen) noexcept;

    [[nodiscard]] bool order_bind_decoders_(proto::BindGeneration gen) noexcept;
    void order_census_bind_(proto::BindGeneration gen) noexcept;

    [[nodiscard]] bool owes_switch_(proto::BindGeneration gen) const noexcept;
    void order_hold_reset_() noexcept;
    void forget_core_() noexcept;

    [[nodiscard]] std::optional<unsigned> run_(MainPassStep::Step step);
    void program_();
    void swap_launcher_();
    void watch_readiness_();

    void upkeep_();

    void watch_nic_();

    [[nodiscard]] LiveApply::With live_with_() noexcept {
        return {
            .ini = ini_,
            .writer = settings_,
            .io = io_,
            .genlock = programmer_.rate_offered(),
            .front_end = negotiated_.core_live() && negotiated_.loaded_profile().host.front_end
        };
    }

    void reload_if_owed_();

    void route_stdout_(StdoutRouter::Sink sink);
    void watch_start_() noexcept;

    void hello_ocram_(hal::OcramPresence presence) noexcept;

    void watch_bridge_() noexcept;

    void watch_session_fate_() noexcept;

    void refresh_clock_() noexcept;
    void end_bridge_session_() noexcept;

    [[nodiscard]] SaveStageDirector::Facts save_facts_() const noexcept;

    [[nodiscard]] bool channel_saves_() const noexcept;

    [[nodiscard]] bool order_probe_(const proto::ResetEdge& edge);

    enum class ResetBar : std::uint8_t { Switch, NoCore, Stale, Loading, Busy };
    [[nodiscard]] std::optional<ResetBar> reset_bar_(CoreScope scope) const noexcept;

    [[nodiscard]] std::optional<ResetBar> core_bar_(CoreScope scope) const noexcept;

    [[nodiscard]] bool await_last_save_(SaveStageDirector::Leave leave);

    [[nodiscard]] bool hold_for_last_save_();

    [[nodiscard]] bool core_taken_() const noexcept;

    [[nodiscard]] BoardReboot::First last_save_first_();

    void settle_reboot_(bool cold, BoardReboot::First first = BoardReboot::First::Nothing) noexcept;
    void free_storage_() noexcept;

    template <class A>
    [[nodiscard]] bool hold_game_(const A& req, const UiRequest::Head& head);
    void retry_held_ask_();
    void drop_held_ask_() noexcept;

    [[nodiscard]] bool save_awaited_() const noexcept;

    void order_mask_ask_();
    void give_up_start_(Errc why, phase::Stimulus on) noexcept;

    [[nodiscard]] bool owe_front_end_(const UiRequest::LoadCore& pending) noexcept;
    [[nodiscard]] bool owe_front_end_always_(const UiRequest::LoadCore& pending) noexcept;
    void fall_back_to_front_end_();
    [[nodiscard]] bool refuse_in_load_(UiRequest::Kind kind, CorrelationTag tag) noexcept;

    template <class A>
    [[nodiscard]] bool admit_(const A& req, CorrelationTag tag) noexcept;
    void step_companion_();
    void step_sidecars_();
    [[nodiscard]] bool savestates_answered_(proto::ActKey gen) const noexcept;
    template <class A>
    void order_(const A& alt) noexcept;
    template <class A>
    bool order_refusable_(const A& alt) noexcept;
    void refuse_started_switch_(Errc why, phase::Stimulus on) noexcept;
    void order_session_up_() noexcept;

    [[nodiscard]] bool take_lw_enable_() noexcept;

    [[nodiscard]] bool bind_stage_for_ladder_() noexcept;

    void note_bootcore_();

    [[nodiscard]] bool arm_restore_ladder_(std::string_view config);

    struct SessionUpFacts {
        bool index0_taken = false;
        bool slot0_held = false;
        bool remembered = false;
        proto::StatusWord status{};
        std::span<const std::string_view> remembered_exts{};
        std::optional<std::string_view> mgl_dir{};
    };

    [[nodiscard]] StartChain::Facts start_facts_(
        std::string_view rbf,
        const SessionUpFacts& up
    ) const;
    [[nodiscard]] std::string start_rbf_() const;

    struct StartRun {
        StartChain chain{};
        StartChain::Place next{};
        bool reset_rode = false;
    };

    struct StartBurst {
        StartChain::Place first;
        StartChain::Place end;
        bool whole = false;
        bool tail = false;
    };

    [[nodiscard]] StartChain::Place order_start_chain_(const StartBurst& b);

    void step_start_chain_();
    [[nodiscard]] bool start_burst_due_() const noexcept;

    void order_end_loading_();
    void order_rbf_tail_(std::string_view path, proto::WideIoIndex dest, proto::FileOffset at);

    struct RememberedFile {
        proto::ConfStrFileRow row;
        std::string path;
    };

    [[nodiscard]] std::vector<RememberedFile> read_remembered_files_() const;
    void order_remembered_files_(std::span<const RememberedFile> files);
    void publish_fabric_();

    void answer_host_edit_(Event::HostEdited edited, CorrelationTag tag) noexcept;

    template <RoutedTo<UiTarget::Saves> A>
    void hand_to_sink_(const A& req, const UiRequest::Head& head);
    template <RoutedTo<UiTarget::Live> A>
    void hand_to_sink_(const A& req, const UiRequest::Head& head);
    template <RoutedTo<UiTarget::HostEdits> A>
    void hand_to_sink_(const A& req, const UiRequest::Head& head);
    template <RoutedTo<UiTarget::Scripts> A>
    void hand_to_sink_(const A& req, const UiRequest::Head& head);

    template <SinkRouted A>
    void turned_away_(const A&, const UiRequest::Head&) noexcept {}

    void turned_away_(const UiRequest::RunScript& req, const UiRequest::Head& head) noexcept;
    void turned_away_(const UiRequest::CheckStorage& req, const UiRequest::Head& head) noexcept;

    [[nodiscard]] bool card_check_allowed_() const noexcept;
    void step_savestate_hold_();
    [[nodiscard]] bool content_ordered_() const noexcept;

    struct MakeCoreFacts {
        bool fabric = false;
        bool identity_bound = false;
    };

    void order_make_core_(const MakeCoreFacts& facts, const svc::ConfigSnapshot& cfg);
    [[nodiscard]] std::string_view make_core_rel_() const noexcept;
    [[nodiscard]] bool build_has_manifest_(const proto::ConfStr& cs) const;
    [[nodiscard]] bool arm_manifest_();
    void abort_start_(Errc why) noexcept;
    void finish_core_made_() noexcept;

    void load_core_config_(cores::ConfigSlot slot, CorrelationTag tag);
    void finish_boot_restore_() noexcept;

    void phase_edge_(phase::Stimulus on, Errc why = Errc::negotiation) noexcept;

    void minted_(phase::Stimulus cause) noexcept;

    void load_minted_(const UiRequest::LoadCore& req, CorrelationTag tag);

    [[nodiscard]] bool retry_sdram_(const proto::ResetEdge& edge, CorrelationTag tag);

    void load_under_(UiRequest::Kind kind, CorrelationTag tag);

    void phase_after_watch_(const ReadinessWatch::Next& end) noexcept;

    void judge_(const phase::SwitchPhase::Taken& t, phase::Stimulus on) noexcept;

    [[nodiscard]] bool rebooting_() const noexcept;
    void end_rebooting_switch_() noexcept;
    void refuse_rebooting_(phase::Stimulus on) noexcept;
    void log_conf_str_(const proto::LinkEvent::ConfStr& c) noexcept;

    void log_program_failed_();

    void answer_irq_rows_(
        const proto::ConfStr& cs,
        std::span<const proto::AxiLwDecl> lw,
        std::optional<hal::LwOffset> owned
    ) noexcept;
    [[nodiscard]] std::chrono::nanoseconds log_now_() const noexcept;

    xthread::PauseLatches& pauses_;
    LinkRxChannel<SeatTag::Main>& rx_;
    OwnerCells& cells_;
    OwnerIo io_;

    const hal::LinkStanding link_standing_;
    const proto::LinkOp::TeardownPicture teardown_picture_;
    const infra::OptRef<hal::ILinkLender> link_lender_;
    std::optional<proto::BindGeneration> granted_;
    std::optional<LendWait> lend_wait_;
    IdentityRecordCell& identity_record_cell_;
    CoreIni ini_;
    CheatCatalogCell& cheat_catalog_cell_;
    const proto::StatusCell& status_cell_;
    const os::IClock& clock_;

    StdoutRouter stdout_router_{};
    bool stdout_armed_ = false;

    bool seats_live_ = false;
    std::uint32_t identity_poll_budget_ = 0;
    std::chrono::milliseconds start_bound_ = kStartBoundMs;

    bool before_seats_ = false;

    bool front_end_armed_ = false;
    FallbackReason fallback_{};
    FixedStr<64, StrFit::Reject> replay_save_root_{};
    RememberedFiles remembered_files_ = RememberedFiles::AsStock;
    ServantGens servant_gens_{};

    IdentityRecord::Stamp identity_stamp_{};
    PathText front_end_image_{};
    BitstreamProgrammer& programmer_;
    ReadinessWatch readiness_;
    const svc::Vfs& vfs_;
    svc::CardWriter card_;
    CardDesk card_desk_;
    NicSetupWatch nic_watch_{};
    OwnerLadder ladder_;
    RtcCadence rtc_{clock_};
    NegotiatedCore negotiated_;
    MountQueue mounts_;
    ServantMounts servants_;
    SaveOwnerMounts save_owners_;
    LauncherLatch launcher_;
    FabricCell& cell_;
    proto::MemSizeCookie cookie_{};
    FabricGeneration fabric_gen_{};
    const hal::FpgaAperture aperture_;
    const BoardOps ops_{};
    BindTail bind_;
    ConfigSaves saves_;
    SettingsWriter settings_;
    LiveApply live_;
    BootcoreOwner bootcore_;

    SlotShelf slots_;
    LoadChoiceCell& load_choice_;
    UartViewCell& uart_view_;
    ManifestCell& manifest_;

    LoadChoiceAsk choice_ask_{};

    HostSettingsDesk host_desk_;

    ScriptRunner scripts_;

    infra::OptRef<hal::IBootHandoff> handoff_;

    struct MadeFacts {
        bool restore_owed = false;
        bool cheat_records = false;
    };

    struct PerStart {

        std::optional<MadeFacts> made{};

        std::optional<proto::LinkOp::CoreReset> reset_owed{};

        bool serial_restart_owed = false;

        std::optional<StartRun> run{};
        BootRestore boot_restore = BootRestore::None;

        bool init_after_files = false;

        CoreLoading loading{};
    };

    PerStart per_start_{};
    CompanionSlot companion_;
    MachineServant machine_;
    SidecarSlot sidecars_;

    const SessionLevelCell& session_level_cell_;
    SessionLevelCell::Reader fate_reader_{};
    SessionLevel fate_{};
    LwStageEndpoint stage_;
    LoadBelt belt_;
    ContentPick content_;
    const SaveStateFactsCell& save_state_facts_;

    const LadderHostAdapter::Edges ladder_edges_;
    LadderHostAdapter::Kept ladder_kept_{};
    CoreBuilder builder_;

    const OsdMaskCell& osd_mask_cell_;
    const MenuFocusCell& menu_focus_cell_;
    SaveStageDirector director_;
    ServantSaveHold save_hold_;
    BoardReboot reboot_;
    CoreSwitch switch_;
    std::optional<UiRequest> held_ask_{};
    bool replaying_ = false;
    PathText boot_companion_{};
    phase::SwitchPhase phase_{};
    MainLogLane::Producer log_;
    infra::Tally refused_names_logged_{};

    const hal::PinLevelCell& pin_levels_;
    ReloadHold reload_hold_{};
    CmosKeeper cmos_;
};

struct OwnerBorrows {
    LinkTxChannel<SeatTag::Main>& inbox;
    LinkRxChannel<SeatTag::Main>& rx;
    EventQueue<SeatTag::Main>& owner_events;
    xthread::WakeRef<SeatTag::Main> main_wake;
    infra::OptRef<const os::EpollSet> main_doorbells{};
    xthread::WakeRef<SeatTag::Io> io_wake;
    xthread::PauseLatches& pauses;
    OwnerCells& cells;

    BoardOps ops{};
    infra::OptRef<hal::IBootHandoff> boot_handoff{};
    BitstreamProgrammer& programmer;
    FabricCell& fabric_cell;
    hal::FpgaAperture aperture{};
    hal::OcramNode ocram_window{};
    infra::OptRef<hal::IOcramPlatform> ocram_platform{};
    infra::OptRef<hal::ocram::Window> ocram_mapped{};
    infra::OptRef<os::IDelay> ocram_delay{};
    const hal::PinLevelCell& pin_levels;
    const os::IClock& clock;
    hal::LinkStanding link_standing{hal::LinkStanding::Live};
    proto::LinkOp::TeardownPicture teardown_picture{proto::LinkOp::TeardownPicture::Leave};
    infra::OptRef<hal::ILinkLender> link_lender{};
    infra::OptRef<ILwReach> lw_reach{};

    const svc::Vfs& vfs;
    const ILoadWindowMap<seat_owner::Main>& window_map;
    const proto::StatusCell& status_cell;
    const MountStatusCell& mount_status_cell;
    const SaveExtentCell& save_extent_cell;
    const SaveLoadCell& save_load_cell;
    const cores::RemountCell& remount_cell;
    const cores::MountReadsCell& mount_reads_cell;
    const svc::MountRefusalCell& mount_refusal_cell;
    const FileTxLevelCell& file_tx_level_cell;
    const SessionLevelCell& session_level_cell;
    SaveStateAttach::AskInbox& save_state_asks;
    const SaveStateFactsCell& save_state_facts;
    SaveStageDirector::Ends save_stages;
    const recents::UiWriteMarks& ui_write_marks;
    infra::OptRef<const svc::disc::DiscReadService::GeomCell> disc_geometry{};

    ConfigCell& config_cell;
    IniCell& ini_cell;
    VideoIniCell& video_ini_cell;
    IniProblemsCell& ini_problems_cell;
    const CoreModeCell& core_mode_cell;
    IdentityRecordCell& identity_record_cell;
    ConfStrCell& conf_str_cell;
    CheatCatalogCell& cheat_catalog_cell;
    LadderStateCell& ladder_cell;
    const OptionCell& option_cell;
    infra::OptRef<launcher::LauncherDemandCell> launcher_demand{};
    std::optional<xthread::WakeRef<SeatTag::Launcher>> launcher_wake{};
    bool stdout_routing{false};
    const OsdMaskCell& osd_mask_cell;
    const MenuFocusCell& menu_focus_cell;
    const ConfigValueCell& config_value_cell;
    ShareGrantCell& share_grant;
    infra::OptRef<svc::NicControlInbox> nic{};
    infra::OptRef<svc::NicCardSetupCell> nic_setup{};
    MainLogLane& log_lane;
    pcm::CompanionHost::Binds& companion_binds;
    const cores::ServantSettledCell& servant_settled;
    const cores::SaveOwnersCell& save_owners;
    ServicesViewCell& services_view;
    HostSettingsPaths host_paths{};
    CardCheckPaths card_check{};
    SlotOccupancyCell& slot_occupancy;
    BootcoreCell& bootcore;
    const DisplayIdCell& display_id;
    LoadChoiceCell& load_choice;
    UartViewCell& uart_view;
    ManifestCell& manifest;
    svc::input::InputRulesCell& input_rules;
    infra::OptRef<const input::HeldKeysCell> held_keys{};

    CoreBay& bay;
    const BayReleasesCell& bay_releases;
    const CoreTerms& core_terms;
    infra::OptRef<hal::IDoorbellSource> doorbell_source{};
    CoreBuilder::SectorCells sectors;
    std::optional<CoreBuilder::EvtCells> evts{};
    CoreBuilder::OsdCells osds;
    CoreBuilder::SysCells sys;
    CoreBuilder::PadCells pads;
    std::optional<CoreBuilder::DiskCells> disks{};

    [[nodiscard]] SessionOwner::Link link() const noexcept;
};

}
