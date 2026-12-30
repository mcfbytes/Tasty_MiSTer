// SPDX-License-Identifier: GPL-3.0-or-later
#include "process_standup.h"

#include <signal.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include "assembly.h"
#include "boot_run.h"
#include "memory_policy_outcome.h"
#include "rt_setup.h"
#include "stack_extent.h"
#include "topology_outcome.h"
#include "wedge_record.h"
#include "seat_set.h"
#include "board_parts.h"
#include "census.h"
#include "fabric_gate.h"
#include "hub.h"
#include "session_mode.h"
#include "process_main.h"
#include "report.h"
#include "app/board_ops.h"
#include "app/front_end_image.h"
#include "app/board_reboot.h"
#include "app/boot_handoff.h"
#include "app/host_settings_writer.h"
#include "app/load_request.h"
#include "infra/error.h"
#include "infra/heartbeat.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/persist.h"
#include "infra/xthread/rt_stats.h"
#include "infra/xthread/wake_flag.h"
#include "infra/seat.h"
#include "infra/seat_set.h"
#include "hal/board_profile.h"
#include "hal/board_windows.h"
#include "hal/boards_table.h"
#include "reactor/executive.h"
#include "hal/irq_pin.h"
#include "hal/board_link.h"
#include "hal/link_timing.h"
#include "hal/program_geometry.h"
#include "hal/fabric_access.h"
#include "os/epoll_floor.h"
#include "os/mmio_region.h"
#include "os/task_sched.h"
#include "svc/vfs.h"

using mister::fw::report;

namespace {

using namespace mister;

void say_write_combine(const hal::BoardProfile& board) noexcept {
    if (board.memory.write_combine
            .resolve(ERR_SITE(), hal::fact_ordinal(hal::FactField::MemoryWriteCombine)))
        return;
    std::fprintf(
        stderr,
        "mister: memory.write_combine is Unmeasured on this row; it gates "
        "nothing\n"
    );
}

std::atomic<int> g_stop_requested TASTY_PERSIST(proc, main_stop_requested){0};
static_assert(std::atomic<int>::is_always_lock_free, "[support.signal]: a handler stores it");

std::atomic<xthread::WakeFlag*> g_main_stop TASTY_PERSIST(proc, main_stop_wire){nullptr};
static_assert(
    std::atomic<xthread::WakeFlag*>::is_always_lock_free,
    "[support.signal]: a handler loads it"
);

extern "C" void on_stop_signal(int) {
    (void)fw::ProcessStandup::latch_stop();
}

alignas(hal::BoardWindows) unsigned char g_windows_storage[sizeof(hal::BoardWindows)] TASTY_PERSIST(
    proc,
    main_board_windows
);
static_assert(
    std::is_trivially_destructible_v<decltype(g_windows_storage)>,
    "the board windows must have no static destructor (mmio.cpp:65-77)"
);

constinit xthread::RtStats stats TASTY_PERSIST(proc, main_rt_stats){};

bool restart_wanted(const app::BoardReboot& reboot) noexcept {
    return reboot.restart_due()
        && fw::ProcessStandup::stop_latch().load(std::memory_order_seq_cst) == 0;
}

void reset_for_owed_restart(app::SessionOwner& owner) {
    const mister::SeatScope main_as_main{mister::SeatTag::Main};
    if (!restart_wanted(owner.board_reboot()))
        return;
    if (auto r = owner.reset_board(true); !r)
        report("BoardReboot::reboot", r.error());
}

[[noreturn]] void exit_poisoned(
    const fw::ThreadAssembly& assembly,
    const fw::SessionMode& mode,
    app::SessionOwner& owner
) {
    const infra::SeatSet poisoned = assembly.poisoned();
    for (const SeatTag s : fw::kJoinOrder) {
        if (!poisoned.contains(s))
            continue;
        infra::JsonOut out;
        to_json(out, fw::WedgeRecord{.seat = s, .tid = assembly.tid(s), .at = fw::WedgeAt::Io});
        mode.voice().wedged(out.take_line());
    }
    reset_for_owed_restart(owner);
    ::_exit(fw::kRtWedgeExitStatus);
}

[[noreturn]] void exit_wedged(
    fw::ThreadAssembly& assembly,
    const xthread::RtStats& rt_stats,
    const Error& why,
    const fw::SessionMode& mode,
    app::SessionOwner& owner
) {
    const std::optional<os::KernelTid> rt_tid = assembly.tid(SeatTag::RT);
    std::optional<os::TaskSched> sched{};
    if (rt_tid) {
        if (const auto row = os::read_task_sched(*rt_tid); row)
            sched = *row;
    }
    const unsigned long long hb = rt_stats.heartbeat.load(std::memory_order_relaxed);
    const auto deadline = std::chrono::duration_cast<std::chrono::milliseconds>(
        fw::kRtStopDeadlineNs
    );
    const fw::WedgeRecord wedge{
        .seat = SeatTag::RT,
        .tid = rt_tid,
        .sched = sched,
        .heartbeat = infra::Heartbeat{hb},
        .deadline = deadline,
        .why = why,
        .at = fw::WedgeAt::Rt,
        .exit = fw::ExitCode::Wedged
    };
    infra::JsonOut out;
    to_json(out, wedge);
    assembly.diag_log().append(out);
    const long long deadline_ms = deadline.count();
    char line[256];
    const int n = std::snprintf(
        line,
        sizeof line,
        "%s: T-RT wedged in %c-state on %s, %lld ms after a stop "
        "(heartbeat %llu); teardown SKIPPED, exit %d\n",
        mode.traits().program,
        wedge.state_text(),
        wedge.wchan_text(),
        deadline_ms,
        hb,
        fw::kRtWedgeExitStatus
    );
    if (n > 0)
        mode.voice().wedged(std::string_view(line, static_cast<std::size_t>(n)));
    reset_for_owed_restart(owner);
    ::_exit(fw::kRtWedgeExitStatus);
}

}

namespace mister::fw {

static_assert(sizeof(ProcessStandup) <= 64 * 1024);

ProcessStandup::StopSignals::StopSignals(StopSet set) noexcept : set_(set) {
    struct sigaction sa{};
    sa.sa_handler = &on_stop_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    for (const StopSignalRow& row : set_) {
        if (row.act != StopAct::LatchAndWakeMain)
            continue;
        (void)::sigaction(row.signal, &sa, nullptr);
        armed_ = true;
    }
}

ProcessStandup::StopSignals::~StopSignals() {
    disarm();
}

void ProcessStandup::StopSignals::disarm() noexcept {
    if (!armed_)
        return;
    armed_ = false;
    struct sigaction sa{};
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    for (const StopSignalRow& row : set_) {
        if (row.act != StopAct::LatchAndWakeMain)
            continue;
        (void)::sigaction(row.signal, &sa, nullptr);
    }
}

bool ProcessStandup::latch_stop() noexcept {
    const int prev = g_stop_requested.exchange(1, std::memory_order_seq_cst);
    if (xthread::WakeFlag* stop = g_main_stop.load(std::memory_order_seq_cst)) {
        stop->request();
    }
    return prev == 0;
}

const std::atomic<int>& ProcessStandup::stop_latch() noexcept {
    return g_stop_requested;
}

ExitCode ProcessStandup::ExitPath::fail() const {
    if (!link_)
        return ExitCode::Refused;
    if (session_) {
        app::LinkSession& sup = session_->sup_;
        app::ExitReboot owed = app::ExitReboot::None;
        session_->settle_save_lane();
        session_->settle_leaving();
        {
            const mister::SeatScope stands_in_for_rt{mister::SeatTag::RT};
            if (auto sd = sup.shutdown(); !sd) {
                report("LinkSession::shutdown", sd.error());
            } else {
                owed = *sd;
            }
        }
        if (owed == app::ExitReboot::Cold)
            session_->reboot_at_exit(ColdRebootCause::UnconfiguredFabric);
        {
            const mister::SeatScope stands_in_for_rt{mister::SeatTag::RT};
            session_->warn_if_unconfigured();
        }
    } else {
        fw::release_link(*link_);
    }
    return ExitCode::Refused;
}

const ProcessStandup::ExitPath::SessionStage& ProcessStandup::ExitPath::session() const {
    if (!session_) {
        fatal(
            Error{Errc::not_found, ERR_SITE(), 0},
            "ExitPath::session() before the session stage"
        );
    }
    return *session_;
}

void ProcessStandup::ExitPath::SessionStage::settle_save_lane() const {
    app::LinkSession& sup = sup_.get();
    bool fio_free = false;
    {
        const mister::SeatScope stands_in_for_rt{mister::SeatTag::RT};

        sup.drop_image_window();
        fio_free = sup.save_lane_fio_free();
    }
    const mister::SeatScope main_as_main{mister::SeatTag::Main};
    handoff_.get().settle_save_lane([&sup, fio_free] {
        const mister::SeatScope step_stands_in_for_rt{mister::SeatTag::RT};
        return sup.settle_save_step(fio_free);
    });
}

void ProcessStandup::ExitPath::SessionStage::settle_leaving() const {
    app::LinkSession& sup = sup_.get();
    const mister::SeatScope main_as_main{mister::SeatTag::Main};
    handoff_.get().settle_save_lane([&sup] {
        const mister::SeatScope step_stands_in_for_rt{mister::SeatTag::RT};
        return sup.settle_leaving_step();
    });
}

void ProcessStandup::ExitPath::SessionStage::reboot_at_exit(ColdRebootCause why) const {
    {

        const mister::SeatScope main_as_main{mister::SeatTag::Main};

        if (why == ColdRebootCause::UnconfiguredFabric) {
            std::fprintf(
                stderr,
                "mister: FPGA left unconfigured by a failed bitstream "
                "program; the bridges stay down (raising them over an "
                "unconfigured fabric is unsafe) and no userland write can "
                "make this board bootable — rebooting now (cold)\n"
            );
        }
        if (auto r = owner_.get().reset_board(true); !r)
            report("BoardReboot::reboot", r.error());
    }
    const mister::SeatScope stands_in_for_rt{mister::SeatTag::RT};
    sup_.get().release_bus();
}

void ProcessStandup::ExitPath::SessionStage::warn_if_unconfigured() const {
    mode_.get().voice().unconfigured(sup_.get());
}

bool ProcessStandup::MainStopSignal::stop_requested() const {
    return g_stop_requested.load() != 0;
}

ProcessStandup::ProcessStandup(SessionMode& mode) noexcept : mode_(mode) {}

ProcessStandup::~ProcessStandup() = default;

int ProcessStandup::run() {

    mode_.title_process();
    if (const SessionMode::Exit rc = mode_.prepare(); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(prelude()); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(identify_board()); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(open_platform()); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(gate_fabric()); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(open_storage()); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(assemble_hub()); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(run_boot_ladder()); rc)
        return process_status(*rc);
    if (const auto rc = step_answer(spawn_seats()); rc)
        return process_status(*rc);
    const Ex<void> ran = supervise();
    return shut_down(ran);
}

std::optional<ExitCode> ProcessStandup::step_answer(const Exit& out) const noexcept {
    if (out.continuing())
        return std::nullopt;
    if (out.leaves_at_once())
        std::exit(process_status(out.status()));
    return out.status();
}

ProcessStandup::Exit ProcessStandup::prelude() noexcept {

    const fw::MemoryPolicyOutcome policy = fw::rt_memory_init(fw::RtMode::Required);
    ev_.kernel = policy.kernel;
    ev_.kernel_rt = policy.kernel_rt;
    ev_.trim_pin = policy.trim_pin;
    ev_.mmap_pin = policy.mmap_pin;
    ev_.mem_lock = policy.mem_lock;
    ev_.vm_compaction = policy.vm;
    if (!policy.verdict) {
        return mode_.refused(
            policy.verdict.error(),
            {"mlockall(MCL_CURRENT|MCL_FUTURE)", " — T-RT must stay resident in RAM"}
        );
    }

    if (auto f = os::check_epoll_pwait2(); !f) {
        return mode_.refused(f.error(), {"epoll_pwait2", " — Linux 5.11 or later required"});
    }

    fw::warn_vm_compaction(ev_.vm_compaction, mode_.traits().program, stderr);

    const fw::StackPrefault stack = fw::prefault_current_stack(hal::kFifoStackBytes.bytes());
    ev_.main_stack_prefault = stack.outcome;
    ev_.main_stack_prefault_bytes = stack.bytes;
    ev_.stack_rlimit_bytes = stack.rlimit;
    return {};
}

ProcessStandup::Exit ProcessStandup::identify_board() {

    auto compatible = hal::read_compatible(hal::kCompatiblePath);
    if (!compatible)
        return mode_.refused(compatible.error(), {hal::kCompatiblePath});
    auto selected = hal::select_board(*compatible);
    if (!selected) {
        mode_.voice().unknown_board(*compatible);
        return mode_.refused(selected.error(), {"no board profile claims this device tree"});
    }
    const hal::BoardProfile& board = **selected;

    if (board.dt_identity == hal::DtIdentity::CompatibleAndModel) {
        const Ex<hal::DtModelText> model = hal::read_dt_model(hal::kModelPath);
        const std::string_view model_text = model ? model->view() : std::string_view{};
        if (const Ex<void> identity = hal::assert_dt_identity(board, model_text); !identity) {
            mode_.voice().wrong_model(board, model_text);
            return mode_.refused(model ? identity.error() : model.error(), {hal::kModelPath});
        }
    }
    board_ = infra::OptRef<const hal::BoardProfile>{board};
    mode_.voice().board(board, *compatible);

    if (hal::renounces_dev_mem(board))
        os::MmioRegion::renounce_dev_mem();

    const fw::TopologyOutcome topology = fw::rt_topology_init(board.threads, fw::RtMode::Required);
    ev_.online_cpus = topology.online;
    ev_.cpu_coverage = topology.coverage;
    ev_.cpu_topology = topology.topology;
    if (!topology.verdict) {
        return mode_.refused(
            topology.verdict.error(),
            {"the board's thread map names a CPU this board does "
             "not have (sysconf(_SC_NPROCESSORS_ONLN))",
             " — fix the thread map in the board row"}
        );
    }

    ev_.main_affinity = fw::pin_current_cpu(board.main_cpu);

    if (auto c = fw::verify_census(); !c) {
        return mode_.refused(
            c.error(),
            {"LinkDecoderDecl census drift", " — the decoder table is out of step with its spec"}
        );
    }

    {
        const auto pinned = hal::pin_irq_affinities(board.irq_pins, board.threads, hal::kProcRoot);
        mode_.voice().irq_pins(pinned);
        ev_.irq_affinity = fw::RtSetup{pinned.all_applied, pinned.first_err};
    }
    return {};
}

ProcessStandup::Exit ProcessStandup::open_platform() {
    const hal::BoardProfile& board = *board_;

    auto opened_windows = hal::BoardWindows::open(board, mode_.traits().windows_notice);
    if (!opened_windows) {
        report("BoardWindows::open", opened_windows.error());
        return exit_.fail();
    }
    hal::BoardWindows& windows = *(new (static_cast<void*>(g_windows_storage))
                                       hal::BoardWindows(std::move(*opened_windows)));

    const fw::OsSeams seams{
        .clock = clock_,
        .delay = delay_,
        .reset = reset_,
        .fbdev = fbdev_,
        .refusals = refusals_
    };
    auto parts = fw::BoardParts::make(board, windows, stats, seams);
    if (!parts) {
        report(parts.error().role, parts.error().why);
        return exit_.fail();
    }
    parts_.emplace(std::move(*parts));

    hal::IBoardLink& link = parts_->link();
    exit_ = ExitPath{link};

    auto exec = reactor::Executive::create(
        stats,
        rt_wake_,
        {.round_timer = infra::OptRef<reactor::RoundTimer>{round_timer_},
         .miss_log = infra::OptRef<reactor::IDeadlineMissSink>{miss_log_}}
    );
    if (!exec) {
        report("Executive::create", exec.error());
        return exit_.fail();
    }
    exec_.emplace(std::move(*exec));

    signals_.emplace(mode_.stop_signals());
    return {};
}

ProcessStandup::Exit ProcessStandup::gate_fabric() {
    const hal::BoardProfile& board = *board_;
    hal::IBoardLink& link = parts_->link();

    const fw::GateRead read = [&link] {
        const mister::SeatScope stands_in_for_rt{mister::SeatTag::RT};
        return fw::read_gate(link);
    }();
    link_standing_ = read.standing;
    switch (fw::gate_verdict(read, board, mode_.traits())) {
        case fw::GateVerdict::Continue:
            return {};
        case fw::GateVerdict::ContinueDark:
            mode_.voice().link_stands_by(board);
            return {};
        case fw::GateVerdict::QuitClean:

            mode_.voice().fabric_not_ready(board);
            return Exit::Leave(ExitCode::Done);
        case fw::GateVerdict::Fail:
            break;
    }
    mode_.voice().fabric_not_ready(board);
    return exit_.fail();
}

Ex<ProcessStandup::OpenedRoot> ProcessStandup::open_root(app::StorageDevice stored) {
    const bool usb = stored == app::StorageDevice::Usb;
    if (usb) {
        if (auto on_usb = svc::Vfs::create(svc::RootChoice::Usb))
            return OpenedRoot{.vfs = std::move(*on_usb)};
    }
    auto on_sd = svc::Vfs::create(svc::RootChoice::Sd);
    if (!on_sd)
        return std::unexpected(on_sd.error());
    return OpenedRoot{.vfs = std::move(*on_sd), .sd_fallback = usb};
}

ProcessStandup::Exit ProcessStandup::open_storage() {

    auto root = open_root(app::HostSettingsWriter{}.next_storage());
    if (!root) {
        report("Vfs::create", root.error());
        return exit_.fail();
    }
    storage_sd_fallback_ = root->sd_fallback;
    power_on_waits_ = storage_sd_fallback_ && !mode_.traits().boot_args.names_core();
    if (storage_sd_fallback_)
        std::fprintf(
            stderr,
            "%s: storage: USB chosen, no USB drive mounted: using the SD card\n",
            mode_.traits().program
        );
    vfs_.emplace(std::move(root->vfs));
    mode_.storage_ready(*vfs_);
    return {};
}

ProcessStandup::Exit ProcessStandup::assemble_hub() {
    const hal::BoardProfile& board = *board_;
    hal::IBoardLink& link = parts_->link();

    std::optional<hal::LinkTimingValues> link_timing{};
    if (*link_standing_ == hal::LinkStanding::Live || parts_->link_lender()) {
        const auto resolved = hal::LinkTimingValues::resolve(board.timing, ERR_SITE());
        if (!resolved) {
            report("LinkTiming", resolved.error());
            return exit_.fail();
        }
        link_timing = *resolved;
    }
    const auto program_chunk = board.program.chunk(ERR_SITE(), app::kProgramBufferChunk);
    if (!program_chunk) {
        report("ProgramFeed", program_chunk.error());
        return exit_.fail();
    }

    say_write_combine(board);

    boot_parts_.emplace(
        fw::BootParts{
            .link = link,
            .bridges = parts_->bridges(),
            .programmer = parts_->programmer(),
            .boot_page = parts_->boot_page(),
            .fpga_mem = board.fpga_mem,
            .lw_window = hal::lw_region(board),
            .ocram_window = hal::ocram_node(board),
            .ocram_platform = parts_->ocram_platform(),
            .link_lender = parts_->link_lender(),
            .lw_reach = parts_->lw_reach(),
            .scanout_ask = parts_->scanout_ask(),
            .pixel_clock_reach = parts_->pixel_clock_reach(),
            .rate_facts = parts_->rate_facts(),
            .regions = board.regions,
            .doorbells = board.doorbells,
            .doorbell_nodes = hal::doorbell_nodes(board),
            .aperture_node = hal::aperture_node(board),
            .video = board.video,
            .pixel_pll = parts_->pixel_pll(),
            .kernel = board.kernel,
            .disk_lamp = parts_->disk_lamp(),
            .threads = board.threads,
            .exec = *exec_,
            .rt_wake = rt_wake_,
            .stats = stats,
            .round_timer = round_timer_,
            .rt_lane = rt_lane_,
            .vfs = *vfs_,
            .rt_evidence = ev_,
            .kernel_rt = ev_.kernel,
            .board_model = board.model,
            .storage_sd_fallback = storage_sd_fallback_,
            .link_timing = link_timing,
            .program_chunk = *program_chunk,
            .link_standing = *link_standing_,
        }
    );

    static_assert(__cpp_aligned_new >= 201606L);

    auto hub = fw::Hub::create(*boot_parts_, stop_signal_, mode_);
    if (!hub)
        return exit_.fail();
    hub_ = std::move(*hub);
    app::LinkSession& session = hub_->link_session();
    app::SessionOwner& owner = hub_->owner();

    handoff_.emplace(owner.sleeper());
    exit_ = ExitPath{link, session, owner, *handoff_, mode_};
    mode_.voice().kernel(ev_.kernel);
    return {};
}

ProcessStandup::Exit ProcessStandup::run_boot_ladder() {

    fw::BootRun boot{fw::BootRun::Wiring{
        .mode = mode_,
        .session = hub_->link_session(),
        .owner = hub_->owner(),
        .rt = hub_->rt_main(),
        .hub = *hub_,
        .handoff = *handoff_,
        .exit = exit_,
        .link = parts_->link(),
        .bridges = parts_->bridges(),
        .awaits_usb = storage_sd_fallback_,
    }};
    return boot.run(link_standing_.value_or(hal::LinkStanding::Live));
}

ProcessStandup::Exit ProcessStandup::spawn_seats() {
    app::LinkSession& session = hub_->link_session();
    fw::ThreadAssembly& assembly = hub_->threads();

    if (auto s = assembly.spawn(fw::RtMode::Required, hub_->seat_mains()); !s) {
        report("ThreadAssembly::spawn", s.error());
        assembly.stop();
        if (auto j = assembly.join(); !j)
            report("ThreadAssembly::join", j.error());
        if (!assembly.poisoned().is_empty())
            exit_poisoned(assembly, mode_, hub_->owner());
        return exit_.fail();
    }

    session.seal_boot_pump();

    const fw::RtSpawn rt_up = assembly.spawn_rt(fw::RtMode::Required, hub_->rt_main());
    if (rt_up.live())
        return {};
    report("ThreadAssembly::spawn_rt(FIFO 40)", *rt_up.failure);

    assembly.mark_quiescing();
    if (rt_up.join_owed()) {
        if (auto j = assembly.stop_and_join_rt(fw::kRtStopDeadlineNs); !j)
            exit_wedged(assembly, stats, j.error(), mode_, hub_->owner());
    }

    const Exit stopping = exit_.fail();
    assembly.stop();
    if (auto j = assembly.join(); !j)
        report("ThreadAssembly::join", j.error());
    if (!assembly.poisoned().is_empty())
        exit_poisoned(assembly, mode_, hub_->owner());
    return stopping;
}

Ex<void> ProcessStandup::supervise() {
    fw::ThreadAssembly& assembly = hub_->threads();
    fw::ProcessMain& process_main = hub_->process_main();
    xthread::WakeFlag& main_stop = hub_->main_stop();

    g_main_stop.store(&main_stop, std::memory_order_seq_cst);
    if (g_stop_requested.load(std::memory_order_seq_cst) != 0)
        main_stop.request();

    process_main.start();
    if (auto j = assembly.stop_and_join_rt(fw::kRtStopDeadlineNs); !j) {
        exit_wedged(assembly, stats, j.error(), mode_, hub_->owner());
    }
    return assembly.rt_result();
}

int ProcessStandup::shut_down(const Ex<void>& ran) {
    app::LinkSession& session = hub_->link_session();
    fw::ThreadAssembly& assembly = hub_->threads();

    if (signals_)
        signals_->disarm();
    g_main_stop.store(nullptr, std::memory_order_release);

    app::ExitReboot exit_owed = app::ExitReboot::None;
    {

        const mister::SeatScope shutdown_stands_in_for_rt{mister::SeatTag::RT};

        assembly.mark_quiescing();

        exit_.session().settle_save_lane();
        exit_.session().settle_leaving();

        if (auto sd = session.shutdown(); !sd) {
            report("LinkSession::shutdown", sd.error());
        } else {
            exit_owed = *sd;
        }
    }
    {

        const mister::SeatScope main_as_main{mister::SeatTag::Main};
        hub_->owner().order_exit_commits();
    }
    if (exit_owed == app::ExitReboot::Cold)
        exit_.session().reboot_at_exit(ColdRebootCause::UnconfiguredFabric);

    exit_.session().warn_if_unconfigured();
    assembly.stop();
    if (auto j = assembly.join(); !j) {
        report("ThreadAssembly::join", j.error());
    }

    if (!assembly.live(SeatTag::Io))
        hub_->land_ui_writes();
    if (!assembly.poisoned().is_empty())
        exit_poisoned(assembly, mode_, hub_->owner());
    if (!ran)
        report("RtMain::start", ran.error());
    {
        const mister::SeatScope main_as_main{mister::SeatTag::Main};
        if (restart_wanted(hub_->owner().board_reboot()))
            restart_program();
    }

    return process_status(mode_.exit_status(ran, hub_->fatal_path()));
}

app::LoadRequest ProcessStandup::command_line_of(Successor next) noexcept {
    app::LoadRequest line{};
    static_assert(app::kFrontEndImage.size() <= app::PathText::kCapacity);
    if (next == Successor::OnMenu)
        (void)line.path.assign(app::kFrontEndImage);
    return line;
}

void ProcessStandup::restart_program() {
    const mister::SeatScope main_as_main{mister::SeatTag::Main};
    app::LinkSession& session = hub_->link_session();

    hub_->process_main().retire_lw_at_exit();
    const Successor next = successor_of(power_on_waits_, app::HostSettingsWriter{}.next_storage());
    const Ex<void> failed = handoff_->re_exec(
        command_line_of(next),
        [this, &session] {
            const mister::SeatScope session_as_rt{mister::SeatTag::RT};
            session.hold_core();
            parts_->link().quiesce();
        },
        [this] { parts_->bridges().leave_for_handoff(); }
    );

    report("BootHandoff::re_exec", failed.error());
    exit_.session().reboot_at_exit(ColdRebootCause::ExecFailed);
    ::_exit(process_status(ExitCode::Refused));
}

}
