// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/connect/usb_adapter_cycle.h"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "infra/errno.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"
#include "os/dir_walk.h"
#include "os/write_all.h"

namespace mister::os::connect {
namespace {

constexpr std::string_view kBluetoothDir{"bluetooth"};
constexpr std::string_view kAdapterPrefix{"hci"};
constexpr std::string_view kAuthorized{"authorized"};
constexpr std::string_view kDeauthorize{"0"};
constexpr std::string_view kAuthorize{"1"};

[[nodiscard]] bool dot_entry(std::string_view name) noexcept {
    return name == "." || name == "..";
}

[[nodiscard]] bool has_adapter(const std::string& dir) noexcept {
    auto device = DirWalk::open(dir.c_str());
    if (!device)
        return false;
    bool found = false;
    for (auto iface = device->next(); iface && *iface; iface = device->next()) {
        const std::string_view name = (*iface)->name;
        if (dot_entry(name))
            continue;
        std::string bt = dir;
        bt.append("/").append(name).append("/").append(kBluetoothDir);
        auto radio = DirWalk::open(bt.c_str());
        if (!radio)
            continue;
        for (auto hci = radio->next(); hci && *hci; hci = radio->next()) {
            if ((*hci)->name.starts_with(kAdapterPrefix))
                found = true;
        }
        if (found)
            break;
    }
    return found;
}

[[nodiscard]] Ex<void> write_text(const std::string& path, std::string_view text) noexcept {
    UniqueFd fd{::open(path.c_str(), O_WRONLY | O_CLOEXEC)};
    if (!fd.valid())
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return write_all(fd, std::as_bytes(std::span{text.data(), text.size()}));
}

}

Ex<UsbDeviceCount> UsbAdapterCycle::cycle() const noexcept {
    auto root = DirWalk::open(root_.c_str());
    if (!root) {
        if (root.error().os_errno() == infra::Errno{ENOENT})
            return UsbDeviceCount{};
        return std::unexpected(root.error());
    }
    UsbDeviceCount cycled{};
    for (auto entry = root->next(); entry && *entry; entry = root->next()) {
        const std::string_view name = (*entry)->name;
        if (dot_entry(name))
            continue;
        std::string device = root_;
        device.append("/").append(name);
        if (!has_adapter(device))
            continue;
        const std::string toggle = device + "/" + std::string{kAuthorized};
        if (!write_text(toggle, kDeauthorize))
            continue;
        (void)write_text(toggle, kAuthorize);
        cycled = cycled.plus_one();
    }
    return cycled;
}

}
