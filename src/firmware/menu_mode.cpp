// SPDX-License-Identifier: GPL-3.0-or-later
#include "menu_mode.h"

#include <signal.h>
#include <unistd.h>

#include <cstdio>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "app/link_session.h"
#include "app/session_owner.h"
#include "hal/boards_table.h"
#include "infra/prelude.h"
#include "menu_wires.h"
#include "report.h"
#include "svc/card_dirs.h"
#include "svc/card_writer.h"

extern char** environ;

namespace mister::fw {

namespace {

constexpr StopSignalRow kMenuStopSignals[] = {
    {SIGINT, StopAct::LatchAndWakeMain},
    {SIGTERM, StopAct::LatchAndWakeMain},
    {SIGHUP, StopAct::LatchAndWakeMain},
    {SIGQUIT, StopAct::LatchAndWakeMain},
    {SIGPIPE, StopAct::AsStarted},
};

const char* irq_pin_verdict(hal::IrqPinOutcome o) {
    using O = hal::IrqPinOutcome;
    switch (o) {
        case O::Applied:
            return "applied";
        case O::NoInterruptsFile:
            return "no readable interrupts list";
        case O::ListTruncated:
            return "interrupts list outgrew the read buffer";
        case O::NoSuchAction:
            return "no interrupt line names this action";
        case O::WriteRefused:
            return "smp_affinity refused the write";
        case O::ReadbackUnreadable:
            return "smp_affinity unreadable after the write";
        case O::ReadbackMismatch:
            return "the kernel kept a different mask";
    }
    return "?";
}

const char* kernel_label(os::KernelRt kernel) noexcept {
    switch (kernel) {
        case os::KernelRt::PreemptRt:
            return "RT";
        case os::KernelRt::NotRt:
            return "non-RT";
        case os::KernelRt::Unknown:
            return "unknown";
    }
    return "?";
}

void announce_irq_pin(const hal::IrqPinResult& r) {
    const int alen = static_cast<int>(r.action.size());
    if (r.outcome == hal::IrqPinOutcome::Applied) {
        std::fprintf(
            stderr,
            "mister: irq %s (%.*s) confined to cpus 0x%s",
            r.irq.text().c_str(),
            alen,
            r.action.data(),
            r.read_back.hex().c_str()
        );
        if (r.effective_known)
            std::fprintf(stderr, ", effective 0x%s", r.effective.hex().c_str());
        std::fputc('\n', stderr);
        return;
    }
    std::fprintf(
        stderr,
        "mister: irq pin %.*s NOT applied: %s",
        alen,
        r.action.data(),
        irq_pin_verdict(r.outcome)
    );
    if (r.err != 0)
        std::fprintf(stderr, " (errno %d)", r.err);
    std::fputs("; boot continues\n", stderr);
}

std::optional<os::ProcessTitle> process_title_of(int argc, char** argv) noexcept {
    Ex<os::ProcessTitle> title = os::ProcessTitle::create(argc, argv, environ);
    if (title)
        return std::optional<os::ProcessTitle>{std::move(*title)};
    report("ProcessTitle::create", title.error());
    return std::nullopt;
}

}

MenuMode::MenuMode(int argc, char** argv) noexcept
    : title_(process_title_of(argc, argv)),
      boot_args_(app::BootArgs::from_argv(argc, argv)) {}

std::unique_ptr<SessionMode::Wires> MenuMode::wires(const BootParts& plat, Ground& ground) {
    return std::make_unique<MenuWires>(plat, ground);
}

std::unique_ptr<SessionMode::Front> MenuMode::front(
    const BootParts& plat,
    Ground& ground,
    infra::OptRef<Wires> slice
) {
    if (!slice)
        fatal(Error{Errc::contract, ERR_SITE(), 0}, "MenuMode::front without its wires");
    return slice->front(plat, ground, std::exchange(title_, std::nullopt));
}

std::unique_ptr<SessionMode::Tail> MenuMode::tail(
    const BootParts&,
    DeviceBlock&,
    ReplayBlock&,
    RecorderBlock&
) {
    return std::make_unique<NoTail>();
}

ExitCode MenuMode::refused(const Error& e, Refusal r) const {
    char what[256];
    (void)std::snprintf(what, sizeof what, "%s%s", r.what, r.cite);
    fatal(e, what);
}

StopSet MenuMode::stop_signals() const noexcept {
    return kMenuStopSignals;
}

ExitCode MenuMode::exit_status(const Ex<void>& ran, FatalPath fatal) const noexcept {
    if (fatal == FatalPath::Held)
        return ExitCode::Refused;
    return ran ? ExitCode::Done : ExitCode::Refused;
}

void MenuMode::StderrVoice::board(
    const hal::BoardProfile& board,
    const hal::CompatibleBlob& blob
) const {
    for (const std::string_view s : board.compatible) {
        if (!blob.contains(s))
            continue;
        std::fprintf(
            stderr,
            "mister: board %.*s (compatible \"%.*s\")%s\n",
            static_cast<int>(board.model.size()),
            board.model.data(),
            static_cast<int>(s.size()),
            s.data(),
            board.verified ? "" : " [UNVERIFIED row]"
        );
        break;
    }
    for (std::size_t i = 0; i < hal::kFactFieldCount; ++i) {
        const auto f = static_cast<hal::FactField>(i);
        const hal::FactStanding standing = hal::fact_standing(board, f);
        if (standing == hal::FactStanding::Measured)
            continue;
        const std::string_view name = hal::fact_field_name(f);
        const char* const says = standing == hal::FactStanding::Provisional
            ? "is PROVISIONAL, a ruled guess until measured"
            : "is Unmeasured; a reader refuses it, none guesses";
        std::fprintf(
            stderr,
            "mister: board %.*s: %.*s %s\n",
            static_cast<int>(board.model.size()),
            board.model.data(),
            static_cast<int>(name.size()),
            name.data(),
            says
        );
    }
}

void MenuMode::StderrVoice::unknown_board(const hal::CompatibleBlob& blob) const {
    std::fprintf(stderr, "mister: no board profile claims this device tree.\n  compatible:");
    for (const char c : blob.raw()) {
        std::fputc(c == '\0' ? ' ' : c, stderr);
    }
    std::fprintf(stderr, "\n  known boards:\n");
    for (const hal::BoardProfile* p : hal::board_table()) {
        std::fprintf(stderr, "    %.*s:", static_cast<int>(p->model.size()), p->model.data());
        for (const std::string_view s : p->compatible) {
            std::fprintf(stderr, " %.*s", static_cast<int>(s.size()), s.data());
        }
        std::fputc('\n', stderr);
    }
}

void MenuMode::StderrVoice::irq_pins(const hal::IrqPinReport& pinned) const {
    if (pinned.table_refused) {
        std::fprintf(
            stderr,
            "mister: irq pins: %zu rows declared, table REFUSED whole "
            "(at most %zu, none on T-RT's core); nothing written\n",
            pinned.declared,
            hal::kMaxIrqPins
        );
    }
    for (std::size_t i = 0; i < pinned.count; ++i)
        announce_irq_pin(pinned.pins[i]);
}

void MenuMode::StderrVoice::wrong_model(
    const hal::BoardProfile& board,
    std::string_view dt_model
) const {
    std::fprintf(
        stderr,
        "mister: board %.*s: the device tree's model is \"%.*s\", not this row's; "
        "refusing the board\n",
        static_cast<int>(board.model.size()),
        board.model.data(),
        static_cast<int>(dt_model.size()),
        dt_model.data()
    );
}

void MenuMode::StderrVoice::fabric_not_ready(const hal::BoardProfile& board) const {
    if (!board.verified) {

        std::fprintf(
            stderr,
            "mister: board %.*s: the FPGA link is not ready (unverified row); quitting\n",
            static_cast<int>(board.model.size()),
            board.model.data()
        );
        return;
    }
    std::printf("\nGPI[31]==1. FPGA is uninitialized or incompatible core loaded.\n");
    std::printf("Quitting. Bye bye...\n");
}

void MenuMode::StderrVoice::link_stands_by(const hal::BoardProfile& board) const {
    std::fprintf(
        stderr,
        "mister: board %.*s: the FPGA link stands by (no link port); continuing dark, "
        "nothing on the fabric mapped or touched\n",
        static_cast<int>(board.model.size()),
        board.model.data()
    );
}

void MenuMode::storage_ready(svc::Vfs& vfs) const {

    svc::CardWriter card{vfs};
    if (auto d = card.ensure_dir(svc::kConfigDir); !d) {
        report("ensure_dir(config)", d.error());
    }
}

void MenuMode::StderrVoice::kernel(os::KernelRt kernel) const {
    std::fprintf(stderr, "mister: kernel: %s\n", kernel_label(kernel));
}

Ex<void> MenuMode::before_boot(app::SessionOwner& owner) const {
    return owner.silence_stdout_for_boot();
}

infra::OptRef<const std::string> MenuMode::boot_handoff(
    const app::SessionOwner& owner
) const noexcept {
    const std::string& exe = owner.boot_handoff();
    if (exe.empty())
        return {};
    return infra::OptRef<const std::string>{exe};
}

void MenuMode::StderrVoice::wedged(std::string_view line) const noexcept {
    const auto w = ::write(STDERR_FILENO, line.data(), line.size());
    (void)w;
}

void MenuMode::StderrVoice::unconfigured(const app::LinkSession& sup) const {
    if (!sup.fpga_unconfigured())
        return;
    if (sup.ever_running()) {
        std::fprintf(
            stderr,
            "mister: FPGA unconfigured and the warm reboot request "
            "did NOT take; power-cycle required or the stock binary "
            "will refuse to boot\n"
        );
        return;
    }

    std::fprintf(
        stderr,
        "mister: FPGA left unconfigured by a failed bitstream program "
        "at BOOT; no automatic reboot is taken for a boot-time "
        "failure; power-cycle (or reboot) required or the stock "
        "binary will refuse to boot\n"
    );
}

}
