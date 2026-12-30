// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_bridges.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string_view>
#include <utility>
#include <variant>

#include "boards/agilex5/agilex5_settled_load.h"
#include "hal/board_profile.h"
#include "hal/fact_field.h"
#include "hal/load_refusal.h"
#include "hal/posted_pair.h"
#include "infra/decimal_text.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

namespace {

[[nodiscard]] infra::DecimalText code_of(const Error& e) noexcept {
    return infra::DecimalText{infra::errc_code(e.code)};
}

}

Bridges::Bridges(
    const hal::BoardProfile& row,
    Programmer& programmer,
    FabricReach& reach,
    infra::OptRef<FbScanout> scanout,
    infra::OptRef<const hal::ScanoutAskCell> asks,
    infra::OptRef<hal::PixelClockReachCell> clock_reach,
    infra::OptRef<hal::RateFactsCell> rate_facts,
    const os::IFbdevProbe& probe,
    const os::IClock& clock,
    os::IDelay& delay,
    os::ISystemReset& reset,
    hal::ILoadRefusalSink& refusals
) noexcept
    : row_(row),
      programmer_(programmer),
      reach_(reach),
      scanout_(scanout),
      asks_(asks),
      clock_reach_(clock_reach),
      rate_cell_(rate_facts),
      probe_(probe),
      clock_(clock),
      delay_(delay),
      reset_(reset),
      refusals_(refusals) {}

Bridges::~Bridges() {

    if (!views_.none()) {
        fatal(Error{Errc::bridge_state, ERR_SITE(), 0}, "agilex5::Bridges: a tier view is out");
    }
    if (custody_ == Custody::Entered && !still_ours_())
        end_on_foreign_fabric_();
    if (custody_ == Custody::Entered)
        (void)leave_("exiting", OnStuck::Proceed, AfterLeave::Unmap);
    unmap_all_();
}

Bridges::Custody Bridges::custody() const noexcept {
    return programmer_.load_record().emptied ? Custody::Empty : custody_;
}

Ex<bool> Bridges::inherited_entry_on_record() const {
    TASTY_SEAT_BODY(Bridges);
    if (custody() != Custody::Unknown || marked_)
        return false;

    const MarkerScan scan = scan_markers(programmer_.loader());
    if (!scan.scanned)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    return !scan.markers().empty();
}

Ex<void> Bridges::pre_program() {
    TASTY_SEAT_BODY(Bridges);
    lending_ = false;

    if (!views_.none()) {
        std::fprintf(
            stderr,
            "agilex5: a tier view is still out (%s); the load is refused\n",
            views_.text().c_str()
        );
        refusals_.refused(hal::LoadRefusal::ViewOut);
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }

    if (custody_ == Custody::Entered && !still_ours_())
        end_on_foreign_fabric_();
    if (custody_ == Custody::Entered) {

        const hal::RegWord stat = shell_->pair_stat();
        if (stat.intersects(ShellWords::kPairOvf)) {
            std::fprintf(
                stderr,
                "agilex5: leaving the core to load: the link pair overflowed (ovf_count %s)\n",
                ShellWords::ovf_count(stat).text().c_str()
            );
        }
        if (auto left = leave_("loading", OnStuck::Refuse, AfterLeave::Unmap); !left)
            return left;
        tell_clock_reach_(hal::PixelClockReach::FixedAtRow);
        sleep_quiesce_();
        return {};
    }

    const bool unknown = custody() == Custody::Unknown
        && (marked_ || adopted_ || !programmer_.load_record().loaded);

    unmap_all_();
    custody_ = Custody::Unknown;
    tell_clock_reach_(hal::PixelClockReach::FixedAtRow);
    if (!unknown)
        return {};
    return stop_inherited_();
}

bool Bridges::adopt_boot_core() {
    TASTY_SEAT_BODY(Bridges);
    if (custody_ != Custody::Unknown || !views_.none() || marked_)
        return false;
    const MarkerScan scan = scan_markers(programmer_.loader());
    if (!scan.scanned || !scan.markers().empty())
        return false;
    if (auto took = programmer_.adopt_boot_load(); !took) {
        std::fprintf(
            stderr,
            "agilex5: no boot loader's core to enter (code %s); it is loaded\n",
            code_of(took.error()).c_str()
        );
        return false;
    }
    adopted_ = true;
    adopt_pending_ = true;
    std::fprintf(stderr, "agilex5: entering the boot loader's core with no load\n");
    return true;
}

Ex<void> Bridges::post_program(const hal::EntryVerdict& verdict) {
    TASTY_SEAT_BODY(Bridges);

    if (!std::exchange(adopt_pending_, false))
        adopted_ = false;

    if (!programmer_.load_record().loaded) {
        tell_clock_reach_(hal::PixelClockReach::FixedAtRow);
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    custody_ = Custody::Loaded;

    for (const infra::PathText& path : deferred_) {
        (void)remove_marker(path);
        std::fprintf(stderr, "agilex5: removed %s: a later load replaced its core\n", path.c_str());
        marked_ = false;
    }
    deferred_.clear();
    if (const auto e = verdict.as_enter()) {
        enter_(*e);
        tell_clock_reach_(entered_clock_reach_());

        if (adopted_ && custody_ != Custody::Entered)
            custody_ = Custody::Unknown;
        return {};
    }
    if (adopted_)
        custody_ = Custody::Unknown;
    tell_clock_reach_(hal::PixelClockReach::FixedAtRow);
    std::fprintf(stderr, "agilex5: the core stays dark: no entry verdict\n");
    return {};
}

void Bridges::enter_(const hal::EntryVerdict::Enter& e) {
    auto proof = reach_.attest(ThisLoad{});
    if (!proof)
        return refuse_enter_("attest", proof.error());
    auto lw = map_shell_(*proof, hal::ProvenLw::Span::Window);
    if (!lw)
        return refuse_enter_("map", lw.error());
    const auto page = lw->block().view<ShellPage>(0u);
    if (!page)
        return refuse_enter_("map", Error{Errc::contract, ERR_SITE(), 0});
    auto port = probe_shell(*page, maps_, e.map);
    if (!port)
        return refuse_enter_("shell probe", port.error());
    if (auto m = port->measure(e.refclk, clock_, delay_); !m)
        return refuse_enter_("measure", m.error());
    if (auto r = port->release(delay_); !r)
        return refuse_enter_("release", r.error());
    proof_.emplace(std::move(*proof));
    shell_lw_.emplace(std::move(*lw));
    shell_.emplace(*port);
    entered_ = EnteredCore{.core = e.core, .rbf = e.rbf, .map = e.map};
    custody_ = Custody::Entered;
    lending_ = true;
    memory_ = shell_->caps().intersects(ShellWords::kCapCoreRam) ? FabricMemory::Calibrating
                                                                 : FabricMemory::Absent;
    calibration_ = os::Deadline::in(clock_, ShellBounds::kCalibrationBound);
    last_access_ = clock_.now();
    last_core_ = e.core;
    if (shell_->caps().intersects(ShellWords::kCapHdmi))
        enter_scanout_(e.core);
    if (shell_->caps().intersects(ShellWords::kCapPclk))
        enter_rate_();
}

void Bridges::enter_rate_() noexcept {
    auto lw = map_page_(
        *proof_,
        kPclkBase,
        hal::LwExtent::of_layout<PclkLayout>(),
        hal::ProvenLw::Span::ThroughBlock
    );
    if (!lw) {
        std::fprintf(
            stderr,
            "agilex5: the pixel-clock page was not mapped (code %s): "
            "vsync_adjust_method is not applied\n",
            code_of(lw.error()).c_str()
        );
        return;
    }
    pclk_ = PclkPage::over(std::move(*lw));
    rate_read_ = os::Deadline::immediate();
}

void Bridges::drop_rate_() noexcept {
    pclk_.reset();
    tell_rate_(hal::RateFacts{});
}

void Bridges::tell_rate_(const hal::RateFacts& facts) noexcept {
    if (facts == told_rate_)
        return;
    told_rate_ = facts;
    if (rate_cell_)
        rate_cell_->publish(facts);
    if (!pclk_)
        return;
    std::fprintf(
        stderr,
        "agilex5: rate match: asked %d way %u locked %d why %u (STATUS %08x GEN_COUNT "
        "%08x)\n",
        facts.asked ? 1 : 0,
        static_cast<unsigned>(facts.way),
        facts.locked ? 1 : 0,
        static_cast<unsigned>(facts.why),
        pclk_->status().bits(),
        pclk_->gen_count().bits()
    );
}

void Bridges::serve_rate(hal::RateMethod method) noexcept {
    TASTY_SEAT_BODY(Bridges);
    if (!pclk_ || custody_ != Custody::Entered)
        return;
    const bool store = pclk_->owes(method);
    if (!store && !rate_read_.expired(clock_))
        return;
    if (!still_ours_())
        end_on_foreign_fabric_();
    if (store)
        pclk_->choose(method);
    rate_read_ = os::Deadline::in(clock_, kRateReadPeriod);
    tell_rate_(PclkLayout::facts(pclk_->status()));
}

std::optional<os::Deadline> Bridges::rate_due() const noexcept {
    TASTY_SEAT_BODY(Bridges);
    if (!pclk_ || custody_ != Custody::Entered)
        return std::nullopt;
    return rate_read_;
}

bool Bridges::rate_offered() const noexcept {
    TASTY_SEAT_BODY(Bridges);
    return pclk_.has_value();
}

bool Bridges::advance_memory_() noexcept {
    switch (shell_->cram()) {
        case CramState::Ready:
            memory_ = FabricMemory::Ready;
            break;
        case CramState::Failed:
            memory_ = FabricMemory::Failed;
            break;
        case CramState::Pending:
            if (calibration_.expired(clock_))
                memory_ = FabricMemory::TimedOut;
            break;
    }
    return memory_ != FabricMemory::Calibrating;
}

hal::PixelClockReach Bridges::entered_clock_reach_() const noexcept {
    if (custody_ != Custody::Entered || !shell_)
        return hal::PixelClockReach::FixedAtRow;
    if (shell_->caps().intersects(ShellWords::kCapPclk))
        return hal::PixelClockReach::FollowsMode;
    std::fprintf(
        stderr,
        "agilex5: the shell has no pixel-clock page (SHELL_CAPS bit 7 clear): the "
        "output is held at 1080p60, whatever video_mode says\n"
    );
    return hal::PixelClockReach::FixedAtRow;
}

void Bridges::tell_clock_reach_(hal::PixelClockReach reach) noexcept {
    if (clock_reach_)
        clock_reach_->publish(reach);
}

void Bridges::enter_scanout_(const hal::CoreName& core) noexcept {
    if (!scanout_)
        return;
    if (!wanted_) {
        const auto facts = probe_.read(row_.video.fb_device);
        if (!facts)
            return refuse_scanout_("fbdev probe", facts.error());
        const hal::ScanoutMode bootstrap{.base = facts->window.start, .mode = facts->mode};
        if (!FbScanout::Settings::of(bootstrap))
            return refuse_scanout_("settings", Error{Errc::bad_format, ERR_SITE(), 0});
        wanted_ = Wanted{.ask = bootstrap, .under = core};
    }
    if (auto en = scanout_->enter(row_, *proof_); !en)
        return refuse_scanout_("enter", en.error());
    said_show_.reset();
    if (!wanted_->under)
        wanted_->under = core;

    if (*wanted_->under == core)
        apply_scanout_();
}

void Bridges::apply_scanout_() noexcept {
    const hal::ScanoutAsk& ask = wanted_->ask;
    if (!ask) {
        if (auto off = scanout_->idle(); !off)
            refuse_scanout_("off", off.error());
        return;
    }
    if (scanout_->flips_to(*ask)) {
        if (auto flipped = scanout_->flip(ask->base); !flipped)
            refuse_scanout_("flip", flipped.error());
        return;
    }
    const auto shown = scanout_->show(*ask);
    if (!shown)
        return refuse_scanout_("show", shown.error());
    say_show_(*shown);
}

void Bridges::say_show_(ShowTaken taken) noexcept {
    if (said_show_ == taken)
        return;
    said_show_ = taken;
    std::fprintf(
        stderr,
        taken == ShowTaken::Accepted
            ? "agilex5: the scan-out block took a new picture size\n"
            : "agilex5: the scan-out block holds a new picture size for its next frame\n"
    );
}

void Bridges::serve_scanout() noexcept {
    TASTY_SEAT_BODY(Bridges);
    if (!asks_)
        return;
    settle_scanout_();
    hal::ScanoutAsk ask{};
    if (!ask_reader_.take_if_changed(*asks_, ask))
        return;
    wanted_ = Wanted{.ask = ask, .under = last_core_};

    if (custody_ == Custody::Entered
        && shell_
        && !shell_->caps().intersects(ShellWords::kCapHdmi)
        && !told_no_block_) {
        told_no_block_ = true;
        std::fprintf(
            stderr,
            "agilex5: a scan-out ask is kept: the entered shell has no scan-out "
            "block (SHELL_CAPS has no HDMI bit)\n"
        );
    }

    if (blanked_ || custody_ != Custody::Entered || !scanout_ || !scanout_->entered())
        return;
    if (!still_ours_())
        end_on_foreign_fabric_();
    apply_scanout_();
}

void Bridges::settle_scanout_() noexcept {
    if (custody_ != Custody::Entered || !scanout_ || !scanout_->pending())
        return;
    if (!still_ours_())
        end_on_foreign_fabric_();
    const auto settled = scanout_->settle();
    if (!settled)
        return refuse_scanout_("show", settled.error());
    if (*settled == Settled::Accepted)
        say_show_(ShowTaken::Accepted);
}

bool Bridges::scanout_unread() const noexcept {
    TASTY_SEAT_BODY(Bridges);
    return asks_ && ask_reader_.unread(*asks_);
}

void Bridges::blank_scanout() noexcept {
    TASTY_SEAT_BODY(Bridges);
    if (blanked_ || custody_ != Custody::Entered || !scanout_ || !scanout_->entered())
        return;
    if (!still_ours_())
        end_on_foreign_fabric_();
    blanked_ = true;
    if (scanout_->blank()) {
        std::fprintf(stderr, "agilex5: the scan-out block is black for the load\n");
        return;
    }
    std::fprintf(
        stderr,
        "agilex5: no frame boundary within %s ms of the black; the load goes on\n",
        infra::DecimalText{Layout::kBlankBound.count()}.c_str()
    );
}

void Bridges::restore_scanout(hal::AfterBlack after) noexcept {
    TASTY_SEAT_BODY(Bridges);
    if (!blanked_)
        return;
    const bool shows = custody_ == Custody::Entered && scanout_ && scanout_->entered();

    const bool asked = shows && wanted_->under == entered_->core;

    if (shows && !(asked && wanted_->ask) && after == hal::AfterBlack::LoadFollows)
        return;
    blanked_ = false;
    if (!shows)
        return;
    if (!still_ours_())
        end_on_foreign_fabric_();
    if (asked)
        return apply_scanout_();
    if (auto off = scanout_->idle(); !off)
        refuse_scanout_("off", off.error());
}

Ex<void> Bridges::idle_scanout_(OnStuck on_stuck) noexcept {
    if (blanked_ && on_stuck == OnStuck::Refuse) {
        if (scanout_->wait_idle())
            return {};
        std::fprintf(
            stderr,
            "agilex5: the black scan-out block raised no idle; CTRL 0 is stored\n"
        );
    }
    return scanout_->idle();
}

Ex<void> Bridges::request_board_reset() {
    TASTY_SEAT_BODY(Bridges);
    if (custody_ == Custody::Entered && !still_ours_())
        end_on_foreign_fabric_();
    if (custody_ == Custody::Entered)
        (void)leave_("rebooting", OnStuck::Proceed, AfterLeave::KeepLend);
    return reset_.restart();
}

void Bridges::leave_for_handoff() noexcept {
    TASTY_SEAT_BODY(Bridges);
    if (custody_ == Custody::Entered && !still_ours_())
        end_on_foreign_fabric_();
    if (custody_ == Custody::Entered) {
        (void)leave_("handing off", OnStuck::Proceed, AfterLeave::KeepLend);
    }
}

Ex<void> Bridges::leave_(const char* going_on, OnStuck on_stuck, AfterLeave after) noexcept {
    lending_ = false;
    if (scanout_ && scanout_->entered()) {
        if (auto idle = idle_scanout_(on_stuck); !idle) {
            if (on_stuck == OnStuck::Refuse) {

                std::fprintf(
                    stderr,
                    "agilex5: the scan-out block did not idle; the load is refused\n"
                );
                refusals_.refused(hal::LoadRefusal::ScanoutNotIdle);
                return std::unexpected(idle.error());
            }
            std::fprintf(
                stderr,
                "agilex5: WARNING the scan-out block did not idle; %s anyway\n",
                going_on
            );
        }
    }
    if (auto idle = shell_->stop_ddr(delay_); !idle) {
        run_ = Run::Stuck;
        if (on_stuck == OnStuck::Refuse) {
            std::fprintf(
                stderr,
                "agilex5: the DDR master did not idle within %s us of RUN 0; the load is "
                "refused and the entered marker kept\n",
                infra::DecimalText{ShellBounds::kDdrIdleBound.count()}.c_str()
            );
            refusals_.refused(hal::LoadRefusal::DdrNotIdle);
            return std::unexpected(idle.error());
        }
        std::fprintf(
            stderr,
            "agilex5: WARNING the DDR master did not idle within %s us of RUN 0; %s "
            "anyway, the entered marker kept\n",
            infra::DecimalText{ShellBounds::kDdrIdleBound.count()}.c_str(),
            going_on
        );
    } else {
        run_ = Run::Low;
        if (marked_)
            (void)remove_marker(programmer_.loader(), entered_->core);
        marked_ = false;
    }
    last_access_ = clock_.now();
    if (after == AfterLeave::Unmap) {
        unmap_all_();
    } else {
        forget_entry_();
    }
    return {};
}

void Bridges::forget_entry_() noexcept {
    lending_ = false;
    if (scanout_)
        scanout_->leave();
    drop_rate_();
    shell_.reset();
    entered_.reset();
    run_ = Run::Low;
    memory_ = FabricMemory::Absent;
    blanked_ = false;
    custody_ = Custody::Unknown;
}

void Bridges::unmap_all_() noexcept {
    if (!views_.none())
        fatal(Error{Errc::bridge_state, ERR_SITE(), 0}, "agilex5::Bridges unmap");
    lending_ = false;
    run_ = Run::Low;
    memory_ = FabricMemory::Absent;
    blanked_ = false;
    if (scanout_)
        scanout_->leave();
    drop_rate_();
    shell_.reset();
    shell_lw_.reset();
    proof_.reset();
    entered_.reset();
    if (custody_ == Custody::Entered)
        custody_ = Custody::Unknown;
}

bool Bridges::still_ours_() const noexcept {
    const Programmer::LoadRecord record = programmer_.load_record();
    if (!holds_a_core(programmer_.loader(), read_state(programmer_.loader())))
        return false;
    if (!record.token)
        return true;
    return compare(record.token, read_token(programmer_.loader())) != Since::LoadedSince;
}

void Bridges::end_on_foreign_fabric_() noexcept {
    std::fprintf(
        stderr,
        "agilex5: the fabric changed under this process (token or state); it is not "
        "touched again\n"
    );
    refusals_.refused(hal::LoadRefusal::ForeignFabric);
    fatal(
        Error{Errc::bridge_state, ERR_SITE(), 0},
        "agilex5::Bridges: a foreign load replaced the fabric"
    );
}

Ex<hal::LwViewHold> Bridges::hold() {
    TASTY_SEAT_BODY(Bridges);
    const auto refuse = [](const char* why) {
        std::fprintf(stderr, "agilex5: no LW view is lent: %s\n", why);
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    };
    if (custody_ != Custody::Entered || !shell_lw_ || !proof_)
        return refuse("the core is not entered");
    if (!lending_)
        return refuse("a leave began; lending reopens at the next entry");
    if (!still_ours_())
        end_on_foreign_fabric_();
    return mint(*shell_lw_, views_);
}

Ex<hal::ReachLend> Bridges::lend() {
    TASTY_SEAT_BODY(Bridges);
    const auto pair = hal::posted_pair(row_);
    if (custody_ != Custody::Entered || !shell_ || !proof_ || !pair)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    if (!still_ours_())
        end_on_foreign_fabric_();
    if (memory_ == FabricMemory::Calibrating && !advance_memory_())
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    if (memory_ == FabricMemory::Failed || memory_ == FabricMemory::TimedOut)
        return std::unexpected(refuse_memory_());
    if (run_ == Run::Stuck) {
        std::fprintf(
            stderr,
            "agilex5: the link pair is not lent: an earlier grant's DDR master never idled "
            "after RUN 0; the entry ends linkless, the entered marker kept\n"
        );
        refusals_.refused(hal::LoadRefusal::DdrNotIdle);
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    if (run_ == Run::Low) {

        const EnteredMarker m{
            .token = programmer_.load_record().token,
            .rbf = entered_->rbf,
            .map = entered_->map
        };
        if (auto w = write_marker(programmer_.loader(), entered_->core, m); !w) {
            const std::string_view step = name(w.error().step);
            std::fprintf(
                stderr,
                "agilex5: the link pair is not lent: the entered marker's %.*s failed "
                "(code %s detail %s); RUN stays 0\n",
                static_cast<int>(step.size()),
                step.data(),
                code_of(w.error().error).c_str(),
                infra::DecimalText{w.error().error.detail}.c_str()
            );
            refusals_.refused(hal::LoadRefusal::MarkerNotWritten);
            return std::unexpected(w.error().error);
        }
        marked_ = true;
        shell_->run();
        run_ = Run::Raised;
    }
    const auto lent = hal::ReachLend::of(shell_lw_->origin_lend(), pair->reach(), *proof_);
    if (!lent)
        return std::unexpected(pair->reach().refusal(Errc::bad_format, ERR_SITE()));
    return *lent;
}

Error Bridges::refuse_memory_() noexcept {
    if (memory_ == FabricMemory::Failed) {
        std::fprintf(
            stderr,
            "agilex5: the link pair is not lent: core RAM failed to calibrate "
            "(the shell's FAIL bit)\n"
        );
        refusals_.refused(hal::LoadRefusal::CoreRamFailed);
    } else {
        std::fprintf(
            stderr,
            "agilex5: the link pair is not lent: core RAM raised neither READY nor FAIL "
            "within %s ms\n",
            infra::DecimalText{ShellBounds::kCalibrationBound.count()}.c_str()
        );
        refusals_.refused(hal::LoadRefusal::CoreRamTimeout);
    }
    return Error{Errc::fabric_memory, ERR_SITE(), 0};
}

void Bridges::withdraw() noexcept {
    TASTY_SEAT_BODY(Bridges);
    lending_ = false;
    if (run_ != Run::Raised || !shell_)
        return;
    if (custody_ == Custody::Entered && !still_ours_())
        end_on_foreign_fabric_();
    if (auto idle = shell_->stop_ddr(delay_); !idle) {
        run_ = Run::Stuck;
        std::fprintf(
            stderr,
            "agilex5: WARNING the unused grant's DDR master did not idle within %s us of "
            "RUN 0; the entered marker is kept and the entry is not granted again\n",
            infra::DecimalText{ShellBounds::kDdrIdleBound.count()}.c_str()
        );
        return;
    }
    (void)remove_marker(programmer_.loader(), entered_->core);
    marked_ = false;
    run_ = Run::Low;
    std::fprintf(stderr, "agilex5: the link was granted and not used: RUN 0, the master idle\n");
}

Ex<hal::ProvenLw> Bridges::map_shell_(
    const hal::FabricReachable& proof,
    hal::ProvenLw::Span span
) const {
    return map_page_(proof, kShellBase, hal::LwExtent::of_layout<ShellPage>(), span);
}

Ex<hal::ProvenLw> Bridges::map_page_(
    const hal::FabricReachable& proof,
    hal::LwOffset at,
    hal::LwExtent len,
    hal::ProvenLw::Span span
) const {
    if (!lw_node_)
        return hal::map_proven_lw(row_, proof, at, len, span);
    const auto lw = std::ranges::find(row_.windows, row_.lw_window, &hal::WindowDecl::id);
    if (lw == row_.windows.end())
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    return hal::ProvenLw::over_fd(proof, lw_node_->get(), lw->region, at, len, span);
}

Ex<void> Bridges::stop_inherited_() noexcept {

    deferred_.clear();
    const MarkerScan scan = scan_markers(programmer_.loader());
    if (!scan.scanned) {
        const std::string_view dir = programmer_.loader().stage_dir;
        std::fprintf(
            stderr,
            "agilex5: the staging directory (%.*s) cannot be scanned for entered markers; "
            "the load is refused\n",
            static_cast<int>(dir.size()),
            dir.data()
        );
        refusals_.refused(hal::LoadRefusal::MarkersUnreadable);
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    if (scan.markers().empty()) {
        marked_ = false;
        if (boot_core_loaded(programmer_.loader()))
            return run_stop_(scan.markers(), "the boot loader's core");
        if (!told_unknown_) {
            told_unknown_ = true;
            std::fprintf(stderr, "agilex5: loading over a fabric this process never entered\n");
        }
        return {};
    }
    const TokenRead now = read_token(programmer_.loader());
    const char* guard = nullptr;
    std::size_t same = 0;
    bool stop = false;
    for (const MarkerScan::Found& f : scan.markers()) {
        if (!f.marker) {
            stop = true;
            if (guard == nullptr)
                guard = "unreadable marker; magic-only guard";
            continue;
        }
        const Since since = compare(f.marker->token, now);
        if (since == Since::SameLoad) {
            stop = true;
            ++same;
        } else if (since == Since::CannotTell) {
            stop = true;
            if (guard == nullptr) {
                guard = now.found == TokenRead::Found::Unreadable
                    ? "token unreadable; magic-only guard"
                    : (!f.marker->token || now.found == TokenRead::Found::Absent)
                    ? "no token; magic-only guard"
                    : "token reset; magic-only guard";
            }
        }
    }
    if (same > 1) {
        std::fprintf(
            stderr,
            "agilex5: WARNING %s markers name the same load\n",
            infra::DecimalText{same}.c_str()
        );
    }
    if (stop)
        return run_stop_(scan.markers(), guard);

    const SettledLoad read = read_settled(programmer_.loader(), delay_);
    if (!read.operating()) {
        std::fprintf(
            stderr,
            "agilex5: a load was attempted since a core of ours was entered and did not "
            "settle on operating; the load is refused and the marker kept\n"
        );
        refusals_.refused(hal::LoadRefusal::LaterLoadUnsettled);
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    for (const MarkerScan::Found& f : scan.markers())
        deferred_.push_back(f.path);
    std::fprintf(
        stderr,
        "agilex5: a later load replaced the core a marker names; it is removed once this "
        "load succeeds\n"
    );
    return {};
}

Ex<void> Bridges::run_stop_(
    std::span<const MarkerScan::Found> markers,
    const char* guard
) noexcept {
    const char* const why = guard != nullptr ? guard : "same load";
    const auto refuse = [this, why](const char* step, hal::LoadRefusal reason) -> Ex<void> {
        std::fprintf(
            stderr,
            "agilex5: the inherited stop (%s) refused the load at %s; the marker kept\n",
            why,
            step
        );
        refusals_.refused(reason);
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    };
    const SettledLoad read = read_settled(programmer_.loader(), delay_);
    const CoreWitness witness = read.witness(programmer_.loader());
    if (witness == CoreWitness::None)
        return refuse("the manager's state", hal::LoadRefusal::InheritedUnproven);
    if (witness == CoreWitness::BootCoreUnknown)
        report_unknown_state(programmer_.loader());
    auto proof = reach_.attest(Inherited{read});
    if (!proof)
        return refuse("the mint", hal::LoadRefusal::InheritedUnproven);
    auto lw = map_shell_(*proof, hal::ProvenLw::Span::ThroughBlock);
    if (!lw)
        return refuse("the map", hal::LoadRefusal::InheritedUnproven);
    const auto page = lw->block().view<ShellPage>(0u);
    if (!page)
        return refuse("the map", hal::LoadRefusal::InheritedUnproven);
    if (ShellPort::magic(*page) != ShellWords::kMagic) {
        remove_all_(markers);
        std::fprintf(
            stderr,
            "agilex5: the inherited stop (%s) found no shell of ours; the markers are "
            "removed\n",
            why
        );
        return {};
    }
    const auto found = ShellWords::map_generation(ShellPort::gen(*page));
    const auto map = found ? map_of(maps_, *found) : std::nullopt;
    if (!map)
        return refuse(
            "SHELL_GEN (a map generation this host does not know)",
            hal::LoadRefusal::InheritedUnproven
        );
    for (const MarkerScan::Found& f : markers) {
        if (f.marker && !(f.marker->map == map->gen)) {
            std::fprintf(
                stderr,
                "agilex5: the inherited stop (%s): the fabric's map generation is not the "
                "marker's; stopping by the fabric's\n",
                why
            );
            break;
        }
    }
    const ShellPort port{*page, *map};

    if (port.caps().intersects(ShellWords::kCapHdmi) && !idle_inherited_block_(*proof))
        return refuse("the scan-out block's idle", hal::LoadRefusal::ScanoutNotIdle);
    if (auto idle = port.stop_ddr(delay_); !idle) {
        std::fprintf(
            stderr,
            "agilex5: the inherited stop (%s): the DDR master did not idle within %s us; "
            "the load is refused and the marker kept\n",
            why,
            infra::DecimalText{ShellBounds::kDdrIdleBound.count()}.c_str()
        );
        refusals_.refused(hal::LoadRefusal::DdrNotIdle);
        return std::unexpected(idle.error());
    }
    remove_all_(markers);
    std::fprintf(
        stderr,
        "agilex5: the inherited stop (%s): RUN 0, the master idle, the markers removed\n",
        why
    );
    return {};
}

Ex<void> Bridges::idle_inherited_block_(const hal::FabricReachable& proof) noexcept {
    if (!scanout_)
        return {};
    if (auto en = scanout_->enter(row_, proof); !en) {
        std::fprintf(
            stderr,
            "agilex5: the inherited stop: no scan-out block of ours answers (code %s); "
            "it is not idled\n",
            code_of(en.error()).c_str()
        );
        return {};
    }
    const Ex<void> idle = scanout_->idle();
    scanout_->leave();
    if (!idle) {
        std::fprintf(stderr, "agilex5: the inherited stop: the scan-out block did not idle\n");
        return idle;
    }
    std::fprintf(stderr, "agilex5: the inherited stop: the scan-out block idled\n");
    return {};
}

void Bridges::remove_all_(std::span<const MarkerScan::Found> markers) noexcept {
    for (const MarkerScan::Found& f : markers)
        (void)remove_marker(f.path);
    marked_ = false;
}

void Bridges::refuse_enter_(const char* step, const Error& e) noexcept {
    std::fprintf(
        stderr,
        "agilex5: the fabric stays unentered after the load (%s: code %s detail %s)\n",
        step,
        code_of(e).c_str(),
        infra::DecimalText{e.detail}.c_str()
    );
}

void Bridges::refuse_scanout_(const char* step, const Error& e) noexcept {
    std::fprintf(
        stderr,
        "agilex5: the shell is entered; the scan-out block does not show (%s: code %s detail %s)\n",
        step,
        code_of(e).c_str(),
        infra::DecimalText{e.detail}.c_str()
    );
}

void Bridges::sleep_quiesce_() noexcept {
    const auto loader = row_.program.loader();
    if (!loader)
        return;
    const auto quiesce = loader->quiesce.resolve(
        ERR_SITE(),
        hal::fact_ordinal(hal::FactField::LoadQuiesceMs)
    );
    if (!quiesce)
        return;
    const auto since = clock_.now() - last_access_;
    if (since < *quiesce) {
        delay_.sleep_for(std::chrono::duration_cast<std::chrono::microseconds>(*quiesce - since));
    }
}

}
