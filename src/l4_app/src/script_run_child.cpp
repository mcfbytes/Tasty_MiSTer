// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/script_runner.h"

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "os/file_create.h"
#include "os/small_file.h"
#include "os/write_all.h"

#include "core_ini_mounts.h"

namespace mister::app {
namespace {

constexpr char kShell[] = "/bin/sh";

constexpr std::size_t kReadChunk = 1024;

constexpr infra::ByteCount kFinalDrainBytes{64 * 1024};

constexpr char kEsc = '\x1b';
constexpr char kCsiOpen = '[';
constexpr char kTab = '\t';
constexpr std::byte kFirstPrintable{0x20};
constexpr std::byte kDelete{0x7f};

constexpr std::byte kCsiFinalFirst{0x40};
constexpr std::byte kCsiFinalLast{0x7e};

constexpr char kFsckReadOnly[] = "-n";

const char* helper_option(CardCheckStep step) noexcept {
    switch (step) {
        case CardCheckStep::Status:
            return "--status";
        case CardCheckStep::Check:
            return "--check-only";
        case CardCheckStep::Schedule:
            return "--schedule";
        case CardCheckStep::Cancel:
            return "--cancel";
    }
    return nullptr;
}

std::optional<infra::PathText> card_node(const CardCheckPaths& paths) noexcept {
    std::vector<char> text(detail::kProcMountsTextMax);
    const auto read = os::read_small_file(paths.mounts, std::span<char>{text});
    if (!read)
        return std::nullopt;
    std::optional<infra::PathText> node = card_device(
        std::string_view{read->data(), read->size()},
        paths.mount_point
    );
    if (!node)
        return std::nullopt;

    if (node->view() != "/dev/root" && os::path_kind(node->c_str()) != os::PathKind::Absent)
        return node;
    if (os::path_kind(paths.fallback_device) == os::PathKind::Absent
        || !node->assign(paths.fallback_device))
        return std::nullopt;
    return node;
}

}

Ex<void> ScriptRunner::start(std::string_view path, CorrelationTag run) {
    TASTY_SEAT_BODY(ScriptRunner);
    if (Ex<void> claimed = claim_(run); !claimed)
        return claimed;
    infra::PathText script;
    if (path.empty() || path.front() != '/' || !script.assign(path)) {
        fail_();
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    const std::array<const char*, 2> argv{kShell, script.c_str()};
    return spawn_(argv);
}

Ex<void> ScriptRunner::claim_(CorrelationTag run) {
    if (child_) {

        out_.refused = run;
        cell_.publish(out_);
        return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
    }
    out_ = ScriptOutput{};
    out_.run = run;
    partial_.clear();
    escape_ = Escape::None;
    pipe_.reset();
    return {};
}

Ex<void> ScriptRunner::spawn_(std::span<const char* const> argv) {
    std::array<int, 2> fds{-1, -1};
    if (::pipe2(fds.data(), O_CLOEXEC) != 0) {
        const Error refused = infra::errno_error(Errc::os, ERR_SITE(), errno);
        fail_();
        return std::unexpected(refused);
    }
    UniqueFd read_end{fds[0]};

    const UniqueFd write_end{fds[1]};
    const int flags = ::fcntl(read_end.get(), F_GETFL);
    if (flags < 0 || ::fcntl(read_end.get(), F_SETFL, flags | O_NONBLOCK) != 0) {
        const Error refused = infra::errno_error(Errc::os, ERR_SITE(), errno);
        fail_();
        return std::unexpected(refused);
    }
    const std::vector<const char*> envp = os::inherited_env();
    Ex<os::ChildProcess> child = os::ChildProcess::spawn(
        {.argv = argv, .envp = envp},
        infra::OptRef<const UniqueFd>{write_end}
    );
    if (!child) {
        fail_();
        return std::unexpected(child.error());
    }
    child_.emplace(std::move(*child));
    pipe_ = std::move(read_end);
    out_.state = ScriptOutput::State::Running;
    cell_.publish(out_);
    return {};
}

Ex<void> ScriptRunner::spawn_check_(const UiRequest::CheckStorage& req) {
    switch (req.checker) {
        case CardChecker::Helper: {
            const char* const option = helper_option(req.step);
            if (option == nullptr)
                break;
            const std::array<const char*, 2> argv{card_.helper, option};
            return spawn_(argv);
        }
        case CardChecker::Plain: {

            if (req.step != CardCheckStep::Check)
                break;
            const std::optional<infra::PathText> node = card_node(card_);
            if (!node)
                break;
            const std::array<const char*, 3> argv{card_.fsck, kFsckReadOnly, node->c_str()};
            return spawn_(argv);
        }
        case CardChecker::None:
            break;
    }
    fail_();
    return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
}

void ScriptRunner::refuse(CorrelationTag run) noexcept {
    TASTY_SEAT_BODY(ScriptRunner);
    if (child_) {
        out_.refused = run;
    } else {
        out_ = ScriptOutput{};
        out_.run = run;
        out_.state = ScriptOutput::State::Failed;
    }
    cell_.publish(out_);
}

Ex<void> ScriptRunner::stop(CorrelationTag run) {
    TASTY_SEAT_BODY(ScriptRunner);
    if (!child_ || run != out_.run)
        return std::unexpected(Error{Errc::stale, ERR_SITE(), 0});
    const bool again = out_.state == ScriptOutput::State::Stopping;
    if (Ex<void> sent = child_->signal(again ? SIGKILL : SIGTERM); !sent)
        return std::unexpected(sent.error());
    if (!again) {
        out_.state = ScriptOutput::State::Stopping;
        cell_.publish(out_);
    }
    return {};
}

std::optional<Errc> ScriptRunner::on(const UiRequest::RunScript& req, const UiRequest::Head& head) {
    TASTY_SEAT_BODY(ScriptRunner);
    if (const Ex<void> started = start(req.path.view(), head.tag);
        !started && started.error().code == Errc::busy)
        return Errc::busy;
    return std::nullopt;
}

std::optional<Errc> ScriptRunner::on(
    const UiRequest::CheckStorage& req,
    const UiRequest::Head& head
) {
    TASTY_SEAT_BODY(ScriptRunner);
    if (const Ex<void> claimed = claim_(head.tag); !claimed)
        return claimed.error().code;
    out_.card = req.step;
    (void)spawn_check_(req);
    return std::nullopt;
}

void ScriptRunner::end_check() noexcept {
    TASTY_SEAT_BODY(ScriptRunner);

    if (!checking() || out_.state == ScriptOutput::State::Stopping)
        return;
    (void)stop(out_.run);
}

std::optional<Errc> ScriptRunner::on(const UiRequest::StopScript& req, const UiRequest::Head&) {
    TASTY_SEAT_BODY(ScriptRunner);
    (void)stop(req.run);
    return std::nullopt;
}

void ScriptRunner::pump() noexcept {
    TASTY_SEAT_BODY(ScriptRunner);
    if (!child_)
        return;
    const infra::Tally before = out_.total;
    drain_(kPumpBytes);
    bool changed = out_.total != before;
    if (const std::optional<os::ChildProcessExit> exit = child_->try_reap()) {
        drain_(kFinalDrainBytes);
        finish_(*exit);
        changed = true;
    }
    if (changed)
        cell_.publish(out_);
}

void ScriptRunner::drain_(infra::ByteCount budget) noexcept {
    std::array<char, kReadChunk> buf{};
    while (pipe_.valid() && !budget.empty()) {
        const std::span<char> into = budget.first_in(std::span<char>{buf});
        const auto filled = os::read_some(pipe_, std::as_writable_bytes(into));
        if (filled && !filled->has_value())
            return;
        if (filled && !(*filled)->empty()) {
            const std::string_view got{into.data(), (*filled)->size()};
            take_(got);
            budget -= infra::ByteCount{got.size()};
            continue;
        }
        pipe_.reset();
    }
}

void ScriptRunner::take_(std::string_view bytes) noexcept {
    while (!bytes.empty()) {
        const std::size_t room = ScriptOutput::kLineMax - partial_.size();
        if (room == 0) {
            end_line_();
            if (bytes.front() == '\n')
                bytes.remove_prefix(1);
            continue;
        }
        const std::size_t nl = bytes.find('\n');
        const std::size_t run = std::min({nl, room, bytes.size()});
        for (const char c : bytes.substr(0, run)) {
            if (keeps_(c))
                (void)partial_.append(std::string_view{c == kTab ? " " : &c, 1});
        }
        bytes.remove_prefix(run);
        if (run == nl) {
            end_line_();
            bytes.remove_prefix(1);
        }
    }
}

bool ScriptRunner::keeps_(char c) noexcept {
    const std::byte b{static_cast<unsigned char>(c)};
    switch (escape_) {
        case Escape::None:
            break;
        case Escape::Started:
            escape_ = c == kCsiOpen ? Escape::Csi : Escape::None;
            return false;
        case Escape::Csi:
            if (b >= kCsiFinalFirst && b <= kCsiFinalLast)
                escape_ = Escape::None;
            return false;
    }
    if (c == kEsc) {
        escape_ = Escape::Started;
        return false;
    }
    return c == kTab || (b >= kFirstPrintable && b != kDelete);
}

void ScriptRunner::end_line_() noexcept {
    out_.keep(partial_);
    partial_.clear();
}

void ScriptRunner::finish_(const os::ChildProcessExit& exit) noexcept {
    if (!partial_.empty())
        end_line_();
    pipe_.reset();
    child_.reset();
    out_.state = ScriptOutput::State::Ended;
    out_.exit = exit;
}

void ScriptRunner::fail_() noexcept {
    out_.state = ScriptOutput::State::Failed;
    cell_.publish(out_);
}

}
