// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/types.h"
#include "proto/capture_tag.h"
#include "proto/disk_act.h"
#include "proto/disk_address.h"
#include "proto/link_sel.h"
#include "proto/types.h"

namespace mister::proto::link {

struct CaptureFrame {
    LinkSel select = LinkSel::Io;
    hal::LinkWord opcode{};
    DiskAddress address{};
    FioWordCount data{};
    CaptureTag tag{};

    static constexpr FioWordCount kLead = FioWordCount{1} + DiskAddress::kWords;

    [[nodiscard]] static constexpr std::optional<CaptureFrame> of(
        const DiskAct& act,
        LinkSel select
    ) noexcept {
        const std::optional<CaptureTag> tag = act.capture();
        const std::optional<DiskAddress> address = act.address();
        if (!tag || !address)
            return std::nullopt;
        return CaptureFrame{
            .select = select,
            .opcode = act.opcode(),
            .address = *address,
            .data = act.data_words(),
            .tag = *tag
        };
    }

    [[nodiscard]] constexpr FioWordCount words() const noexcept { return kLead + data; }

    friend constexpr bool operator==(const CaptureFrame&, const CaptureFrame&) = default;
};

}
