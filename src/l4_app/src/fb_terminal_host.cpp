// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/fb_terminal_host.h"

#include <cerrno>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "app/video_wire.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/file_create.h"
#include "os/write_all.h"

namespace mister::app {

static_assert(FbTerminalHost::kResumeSettle > VideoWire::kSettleBound + os::kVtSettle);

FbTerminalHost::FbTerminalHost(Wiring w) noexcept : w_(static_cast<Wiring&&>(w)) {}

bool FbTerminalHost::write_script_(const TerminalScript& script) noexcept {
    const char* path = w_.recipe.script_path().c_str();
    (void)os::remove_file(path);

    auto fd = os::open_created(
        path,
        os::OpenFlags::write_only().creating().exclusive(),
        kTerminalScriptMode
    );
    if (!fd)
        return false;
    return os::write_all(*fd, std::as_bytes(std::span(script.text()))).has_value();
}

Ex<void> FbTerminalHost::launch(const TerminalScript& script) noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    if (phase_ == TerminalPhase::Starting
        || phase_ == TerminalPhase::Running
        || (phase_ == TerminalPhase::Detached && child_running())) {
        return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
    }
    if (!write_script_(script)) {
        phase_ = TerminalPhase::Failed;
        return std::unexpected(infra::errno_error(Errc::io, ERR_SITE(), errno));
    }
    auto lease = w_.fb.raise(FbTenant::Terminal);
    if (!lease) {
        phase_ = TerminalPhase::Failed;
        return std::unexpected(lease.error());
    }
    lease_ = *lease;
    drop_owed_ = false;
    applies_seen_ = w_.video_stats.sample().value.applies;
    if (auto asked = w_.vt.activate(kTerminalVt); !asked) {
        drop_lease_();
        phase_ = TerminalPhase::Failed;
        return std::unexpected(asked.error());
    }
    settle_by_ = os::Deadline::in(w_.clock, os::kVtSettle);
    raise_owed_ = false;
    spawn_owed_ = true;
    last_path_ = script.path();
    phase_ = TerminalPhase::Starting;
    return {};
}

bool FbTerminalHost::left_running() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    reap_();
    return phase_ == TerminalPhase::Detached;
}

void FbTerminalHost::resume() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    if (phase_ != TerminalPhase::Detached)
        return;

    if (lease_ && !w_.fb.holds(*lease_))
        lease_.reset();
    raise_owed_ = true;

    missed_ = true;
    settle_by_ = os::Deadline::in(w_.clock, kResumeSettle);
    spawn_owed_ = false;
    phase_ = TerminalPhase::Starting;
}

void FbTerminalHost::spawn_() noexcept {
    std::vector<const char*> argv;
    argv.reserve(w_.recipe.argv().size());
    for (const std::string& arg : w_.recipe.argv())
        argv.push_back(arg.c_str());
    const std::vector<const char*> envp = os::inherited_env();
    auto child = os::ChildProcess::spawn(
        {.argv = argv, .envp = envp, .tty = w_.recipe.tty(), .kept_fd = -1}
    );
    if (!child) {
        drop_lease_();
        phase_ = TerminalPhase::Failed;
        return;
    }
    child_.emplace(std::move(*child));
    exited_clean_ = false;
    phase_ = TerminalPhase::Running;
}

void FbTerminalHost::reap_() noexcept {
    if (!child_.has_value())
        return;
    const std::optional<os::ChildProcessExit> ended = child_->try_reap();
    if (!ended)
        return;
    exited_clean_ = ended->succeeded();
    child_.reset();
    if (phase_ == TerminalPhase::Running)
        phase_ = TerminalPhase::Ended;
    else if (phase_ == TerminalPhase::Detached)
        phase_ = TerminalPhase::Idle;
}

void FbTerminalHost::drop_lease_() noexcept {
    if (!lease_) {
        drop_owed_ = false;
        return;
    }
    if (w_.fb.drop(*lease_) || !w_.fb.holds(*lease_)) {
        lease_.reset();
        drop_owed_ = false;
        return;
    }
    drop_owed_ = true;
}

void FbTerminalHost::retry_drop_() noexcept {
    if (!drop_owed_)
        return;
    if (!lease_) {
        drop_owed_ = false;
        return;
    }
    if (w_.fb.drop(*lease_) || !w_.fb.holds(*lease_)) {
        lease_.reset();
        drop_owed_ = false;
    }
}

void FbTerminalHost::reraise_() noexcept {
    auto lease = w_.fb.raise(FbTenant::Terminal);
    if (!lease)
        return;
    lease_ = *lease;
    drop_owed_ = false;
    raise_owed_ = false;
}

bool FbTerminalHost::vt_in_text_() noexcept {
    return w_.vt_mode.text_mode(kTerminalVt).value_or(true);
}

bool FbTerminalHost::vt_landed_() noexcept {
    return w_.vt.active() == kTerminalVt && (vt_in_text_() || settle_by_.expired(w_.clock));
}

void FbTerminalHost::settle_() noexcept {

    if (lease_ && !w_.fb.holds(*lease_)) {
        detach();
        return;
    }
    if (raise_owed_) {
        applies_seen_ = w_.video_stats.sample().value.applies;
        reraise_();
    }
    if (!raise_owed_ && vt_landed_()) {
        missed_ = false;

        if (lease_ && vt_in_text_())
            w_.fb.rewrite_mode(*lease_);
        if (spawn_owed_)
            spawn_();
        else
            phase_ = child_running() ? TerminalPhase::Running : TerminalPhase::Ended;
        return;
    }
    if (settle_by_.expired(w_.clock)) {
        detach();
        if (spawn_owed_)
            phase_ = TerminalPhase::Failed;
        return;
    }

    (void)w_.vt.activate(kTerminalVt);
}

void FbTerminalHost::serve() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    reap_();
    if (phase_ == TerminalPhase::Starting) {
        settle_();
        return;
    }
    retry_drop_();
    if (lease_ && !w_.fb.holds(*lease_)) {
        detach();
        return;
    }

    if (lease_ && !drop_owed_ && w_.video_stats.sample().value.applies != applies_seen_) {
        applies_seen_ = w_.video_stats.sample().value.applies;
        reraise_();
    }
}

void FbTerminalHost::finish() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    if (child_running()) {
        detach();
        return;
    }
    child_.reset();
    drop_lease_();
    phase_ = TerminalPhase::Idle;
}

void FbTerminalHost::leave() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    detach();
    missed_ = false;
}

void FbTerminalHost::detach() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    drop_lease_();
    if (child_running()) {
        phase_ = TerminalPhase::Detached;
        return;
    }
    child_.reset();
    phase_ = TerminalPhase::Idle;
}

void FbTerminalHost::on_pause() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    detach();
}

void FbTerminalHost::on_stop() noexcept {
    TASTY_SEAT_BODY(FbTerminalHost);
    drop_lease_();
    if (child_.has_value()) {
        child_->abandon();
        child_.reset();
    }
    phase_ = TerminalPhase::Idle;
}

}
