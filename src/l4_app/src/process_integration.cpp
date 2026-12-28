// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/process_integration.h"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>

#include "infra/file_mode.h"
#include "infra/prelude.h"
#include "os/file_create.h"
#include "infra/unique_fd.h"
#include "hal/self_affinity.h"
#include "os/small_file.h"
#include "os/run_sync.h"
#include "os/write_all.h"

namespace mister::app::proc {

namespace {

constexpr os::ChildProcessExit::ExitStatus kExecFailed{127};

[[nodiscard]] Ex<void> run_helper(std::span<const char* const> argv) {
    const auto rc = os::run_sync(argv);
    if (!rc)
        return std::unexpected(rc.error());
    if (rc->exited_with(kExecFailed))
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 127});
    return {};
}

constexpr const char* kMlinkUtil = "/sbin/mlinkutil";

constexpr std::string_view kSdMount = "/media/fat/";
constexpr const char* kSoundfontFile = "/tmp/ML_SOUNDFONT";
constexpr const char* kControlFile = "/tmp/ML_CONTROL";
constexpr std::string_view kSoundfontDir = "linux/soundfonts";

}

[[nodiscard]] Ex<os::ChildProcessExit> uartmode_script(UartMode mode) {

    char n[8] = {};
    const int len = std::snprintf(n, sizeof n, "%u", static_cast<unsigned>(mode));
    if (len <= 0)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    const std::array<const char*, 2> argv{"uartmode", n};
    auto rc = os::run_sync(argv);
    if (!rc)
        return std::unexpected(rc.error());

    if (rc->exited_with(os::ChildProcessExit::ExitStatus{kExecFailed})) {
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 127});
    }
    if (rc->reap_failed())
        return std::unexpected(Error{Errc::os, ERR_SITE(), 0});
    return *rc;
}

[[nodiscard]] Ex<void> mlinkutil_baud(cores::BaudRate baud) {
    const std::string speed{baud.text().view()};
    const std::array<const char*, 3> argv{kMlinkUtil, "BAUD", speed.c_str()};
    return run_helper(argv);
}

[[nodiscard]] Ex<void> mlinkutil_soundfont(std::string_view relative_path) {
    const std::string path = std::string{kSdMount}.append(relative_path);
    const std::array<const char*, 3> argv{kMlinkUtil, "FSSFONT", path.c_str()};
    return run_helper(argv);
}

[[nodiscard]] Ex<void> mlinkutil_sysex(const Mt32SysEx& message) {
    const auto hex = [](std::uint8_t byte) {
        std::array<char, 3> text{};
        (void)std::snprintf(text.data(), text.size(), "%02X", static_cast<unsigned>(byte));
        return text;
    };
    const std::array<char, 3> command = hex(static_cast<std::uint8_t>(message.command));
    const std::array<char, 3> operand = hex(
        std::to_integer<std::uint8_t>(message.operand.value_or(std::byte{}))
    );
    std::array<const char*, 7> argv{kMlinkUtil, "SYSEX", "F0", "7D", command.data()};
    std::size_t n = 5;
    if (message.operand)
        argv[n++] = operand.data();
    argv[n++] = "F7";
    const auto rc = os::run_sync(std::span<const char* const>{argv}.first(n));
    if (!rc)
        return std::unexpected(rc.error());
    if (!rc->exited_with(os::ChildProcessExit::ExitStatus{0}))
        return std::unexpected(Error{Errc::os, ERR_SITE(), 0});
    return {};
}

[[nodiscard]] bool mlinkutil_listening() noexcept {
    return os::path_kind(kControlFile) != os::PathKind::Absent;
}

[[nodiscard]] std::string midilink_soundfont() {
    constexpr std::size_t kLineMax = 254;
    std::array<char, kLineMax> buf{};
    const auto text = os::read_small_file(kSoundfontFile, buf);
    if (!text)
        return std::string{kSoundfontDir};
    const std::string_view line{text->data(), text->size()};
    const std::string_view kept = line.substr(0, line.find('\n'));
    return std::string{kept.starts_with(kSdMount) ? kept.substr(kSdMount.size()) : kept};
}

[[nodiscard]] bool usb_midi_present() noexcept {
    return os::path_kind("/dev/midi1") != os::PathKind::Absent
        || os::path_kind("/dev/ttyUSB0") != os::PathKind::Absent;
}

[[nodiscard]] Ex<void> killall(const char* name) {

    const std::array<const char*, 2> argv{"killall", name};
    return run_helper(argv);
}

void widen_ui_affinity() noexcept {
    if (const auto w = hal::widen_self_affinity(); !w)
        std::fprintf(
            stderr,
            "mister: T-UI affinity widen not applied (Errc=%u detail=%u)\n",
            static_cast<unsigned>(w.error().code),
            w.error().detail
        );
}

void restore_ui_affinity() noexcept {
    if (const auto n = hal::restore_self_affinity(); !n)
        std::fprintf(
            stderr,
            "mister: T-UI affinity narrow not applied (Errc=%u detail=%u)\n",
            static_cast<unsigned>(n.error().code),
            n.error().detail
        );
}

[[nodiscard]] Ex<void> write_tmp_handoff(const char* path, std::string_view data) {

    constexpr os::OpenFlags kHandoffFlags = os::OpenFlags::write_only().creating().truncating();
    static_assert(kHandoffFlags.open_word() == (O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC));
    auto fd = os::open_created(path, kHandoffFlags, infra::kSharedFileMode);
    if (!fd)
        return std::unexpected(fd.error().refusal(Errc::os, ERR_SITE()));
    os::write_all_best_effort(*fd, std::as_bytes(std::span(data)));
    return {};
}

}
