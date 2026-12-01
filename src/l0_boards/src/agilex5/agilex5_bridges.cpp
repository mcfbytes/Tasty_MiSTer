// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_bridges.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>
#include <variant>

#include "boards/agilex5/agilex5_settled_load.h"
#include "hal/board_profile.h"
#include "hal/fact_field.h"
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
    const Programmer& programmer,
    FabricReach& reach,
    infra::OptRef<FbScanout> scanout,
    const os::IFbdevProbe& probe,
    const os::IClock& clock,
    os::IDelay& delay,
    os::ISystemReset& reset
) noexcept
    : row_(row),
      programmer_(programmer),
      reach_(reach),
      scanout_(scanout),
      probe_(probe),
      clock_(clock),
      delay_(delay),
      reset_(reset) {}

Bridges::~Bridges() {

    if (!views_.none()) {
        fatal(Error{Errc::bridge_state, ERR_SITE(), 0}, "agilex5::Bridges: a tier view is out");
    }
    if (custody_ == Custody::Entered && !still_ours_())
        drop_untouched_();
    if (custody_ == Custody::Entered)
        (void)leave_("exiting", OnStuck::Proceed, AfterLeave::Unmap);
    unmap_all_();
}

Bridges::Custody Bridges::custody() const noexcept {
    return programmer_.load_record().emptied ? Custody::Empty : custody_;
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
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }

    if (custody_ == Custody::Entered && !still_ours_())
        drop_untouched_();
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
        sleep_quiesce_();
        return {};
    }

    const bool unknown = custody() == Custody::Unknown
        && (marked_ || !programmer_.load_record().loaded);

    unmap_all_();
    custody_ = Custody::Unknown;
    if (!unknown)
        return {};
    return stop_inherited_();
}

Ex<void> Bridges::post_program(const hal::EntryVerdict& verdict) {
    TASTY_SEAT_BODY(Bridges);

    if (!programmer_.load_record().loaded)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    custody_ = Custody::Loaded;

    for (std::size_t i = 0; i < deferred_count_; ++i) {
        (void)remove_marker(deferred_[i]);
        std::fprintf(
            stderr,
            "agilex5: removed %s: a later load replaced its core\n",
            deferred_[i].c_str()
        );
        marked_ = false;
    }
    deferred_count_ = 0;
    if (const auto e = verdict.as_enter()) {
        enter_(*e);
        return {};
    }
    const auto dark = verdict.as_dark();
    const std::string_view why = dark ? hal::name(dark->why) : std::string_view("no entry verdict");
    std::fprintf(
        stderr,
        "agilex5: the core stays dark: %.*s\n",
        static_cast<int>(why.size()),
        why.data()
    );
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
    last_access_ = clock_.now();
    if (shell_->caps().intersects(ShellWords::kCapHdmi))
        enter_scanout_();
}

void Bridges::enter_scanout_() noexcept {
    if (!scanout_)
        return;
    const auto facts = probe_.read(row_.video.fb_device);
    if (!facts)
        return refuse_scanout_("fbdev probe", facts.error());
    if (!FbScanout::Settings::of({.base = facts->window.start, .mode = facts->mode}))
        return refuse_scanout_("settings", Error{Errc::bad_format, ERR_SITE(), 0});
    if (auto en = scanout_->enter(row_, *proof_); !en)
        return refuse_scanout_("enter", en.error());
}

Ex<void> Bridges::request_board_reset() {
    TASTY_SEAT_BODY(Bridges);
    if (custody_ == Custody::Entered && !still_ours_())
        drop_untouched_();
    if (custody_ == Custody::Entered)
        (void)leave_("rebooting", OnStuck::Proceed, AfterLeave::KeepLend);
    return reset_.restart();
}

void Bridges::leave_for_handoff() noexcept {
    TASTY_SEAT_BODY(Bridges);
    if (custody_ == Custody::Entered && !still_ours_())
        drop_untouched_();
    if (custody_ == Custody::Entered) {
        (void)leave_("handing off", OnStuck::Proceed, AfterLeave::KeepLend);
    }
}

Ex<void> Bridges::leave_(const char* going_on, OnStuck on_stuck, AfterLeave after) noexcept {
    lending_ = false;
    if (scanout_ && scanout_->entered()) {
        if (auto idle = scanout_->idle(); !idle) {
            if (on_stuck == OnStuck::Refuse) {

                std::fprintf(
                    stderr,
                    "agilex5: the scan-out block did not idle; the load is refused\n"
                );
                return std::unexpected(idle.error());
            }
            std::fprintf(
                stderr,
                "agilex5: WARNING the scan-out block did not idle; %s anyway\n",
                going_on
            );
        }
        scanout_->leave();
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
    shell_.reset();
    entered_.reset();
    run_ = Run::Low;
    custody_ = Custody::Unknown;
}

void Bridges::unmap_all_() noexcept {
    if (!views_.none())
        fatal(Error{Errc::bridge_state, ERR_SITE(), 0}, "agilex5::Bridges unmap");
    lending_ = false;
    run_ = Run::Low;
    if (scanout_)
        scanout_->leave();
    shell_.reset();
    shell_lw_.reset();
    proof_.reset();
    entered_.reset();
    if (custody_ == Custody::Entered)
        custody_ = Custody::Unknown;
}

bool Bridges::still_ours_() const noexcept {
    const Programmer::LoadRecord record = programmer_.load_record();
    if (read_state(programmer_.loader()) != ManagerState::Operating)
        return false;
    if (!record.token)
        return true;
    return compare(record.token, read_token(programmer_.loader())) != Since::LoadedSince;
}

void Bridges::drop_untouched_() noexcept {
    std::fprintf(
        stderr,
        "agilex5: the fabric changed under this process (token or state); it is not "
        "touched again\n"
    );
    forget_entry_();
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
    if (!still_ours_()) {
        drop_untouched_();
        return refuse("the fabric changed");
    }
    return mint(*shell_lw_, views_);
}

Ex<hal::ReachLend> Bridges::lend() {
    TASTY_SEAT_BODY(Bridges);
    const auto pair = hal::posted_pair(row_);
    if (custody_ != Custody::Entered || !shell_ || !proof_ || !pair)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    if (!still_ours_()) {
        drop_untouched_();
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    if (run_ == Run::Stuck) {
        std::fprintf(
            stderr,
            "agilex5: the link pair is not lent: an earlier grant's DDR master never idled "
            "after RUN 0; the entry ends linkless, the entered marker kept\n"
        );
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

void Bridges::withdraw() noexcept {
    TASTY_SEAT_BODY(Bridges);
    lending_ = false;
    if (run_ != Run::Raised || !shell_)
        return;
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
    const auto len = hal::LwExtent::of_layout<ShellPage>();
    if (!lw_node_)
        return hal::map_proven_lw(row_, proof, kShellBase, len, span);
    const auto lw = std::ranges::find(row_.windows, row_.lw_window, &hal::WindowDecl::id);
    if (lw == row_.windows.end())
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    return hal::ProvenLw::over_fd(proof, lw_node_->get(), lw->region, kShellBase, len, span);
}

Ex<void> Bridges::stop_inherited_() noexcept {

    deferred_count_ = 0;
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
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    if (scan.markers().empty()) {
        marked_ = false;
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
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    for (const MarkerScan::Found& f : scan.markers())
        deferred_[deferred_count_++] = f.path;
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
    const auto refuse = [why](const char* step) -> Ex<void> {
        std::fprintf(
            stderr,
            "agilex5: the inherited stop (%s) refused the load at %s; the marker kept\n",
            why,
            step
        );
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    };
    const SettledLoad read = read_settled(programmer_.loader(), delay_);
    if (!read.operating())
        return refuse("the manager's state");
    auto proof = reach_.attest(Inherited{read});
    if (!proof)
        return refuse("the mint");
    auto lw = map_shell_(*proof, hal::ProvenLw::Span::ThroughBlock);
    if (!lw)
        return refuse("the map");
    const auto page = lw->block().view<ShellPage>(0u);
    if (!page)
        return refuse("the map");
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
        return refuse("SHELL_GEN (a map generation this host does not know)");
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
    if (auto idle = port.stop_ddr(delay_); !idle) {
        std::fprintf(
            stderr,
            "agilex5: the inherited stop (%s): the DDR master did not idle within %s us; "
            "the load is refused and the marker kept\n",
            why,
            infra::DecimalText{ShellBounds::kDdrIdleBound.count()}.c_str()
        );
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
        "agilex5: the shell is entered; the scan-out block is not (%s: code %s detail %s)\n",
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
