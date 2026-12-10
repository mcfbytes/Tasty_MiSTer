// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/uinput_remote.h"

#include <linux/uinput.h>

#include <utility>

#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "os/write_all.h"
#include "uinput_device.h"

namespace mister::os {

namespace {

[[nodiscard]] bool emit(const UniqueFd& fd, const input_event& ev) noexcept {
    return write_all(fd, infra::bytes_of(ev)).has_value();
}

}

Ex<void> UinputRemote::open() noexcept {
    TASTY_SEAT_BODY(UinputRemote);
    if (fd_.valid())
        return {};
    Ex<UniqueFd> fd = detail::open_key_device(kName);
    if (!fd)
        return std::unexpected(fd.error());
    fd_ = std::move(*fd);
    return {};
}

void UinputRemote::key(std::uint16_t code, bool down) noexcept {
    TASTY_SEAT_BODY(UinputRemote);
    if (!fd_.valid())
        return;
    input_event key_event{};
    key_event.type = EV_KEY;
    key_event.code = code;
    key_event.value = down ? 1 : 0;
    if (emit(fd_, key_event)) {
        input_event sync_event{};
        sync_event.type = EV_SYN;
        sync_event.code = SYN_REPORT;
        sync_event.value = 0;
        (void)emit(fd_, sync_event);
    }
}

}
