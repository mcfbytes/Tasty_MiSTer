// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "cores/mailbox_req_id.h"
#include "cores/mailbox_types.h"
#include "cores/share_page.h"
#include "hal/fpga_memory.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/seat.h"

namespace mister::app {

class SharePage final : public cores::ISharePage {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit SharePage(hal::FpgaMemory page) noexcept;

    SharePage(SharePage&&) noexcept = default;
    SharePage& operator=(SharePage&&) noexcept = delete;
    SharePage(const SharePage&) = delete;
    SharePage& operator=(const SharePage&) = delete;

    [[nodiscard]] infra::ByteCount size() const noexcept override;
    [[nodiscard]] cores::MailboxWord request_word() const noexcept override;
    void read(infra::ByteOffset at, std::span<std::byte> into) const noexcept override;
    void write(infra::ByteOffset at, std::span<const std::byte> from) noexcept override;
    void acknowledge(cores::MailboxReqId id) noexcept override;

private:
    void put_(infra::ByteOffset at, std::span<const std::byte> from) noexcept;

    hal::FpgaMemory page_;
};

}
