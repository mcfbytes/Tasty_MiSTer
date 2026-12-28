// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include "cores/x86/dos_attr.h"
#include "cores/x86/dos_entry.h"
#include "cores/x86/dos_long.h"
#include "cores/x86/dos_share_reply.h"
#include "cores/x86/dos_stamp.h"
#include "infra/byte_count.h"
#include "svc/file_facts.h"

namespace mister::cores::x86 {

struct LongInfo {
    DosAttr attr{};
    DosStamp stamp{};
    DosLong size{};

    [[nodiscard]] static LongInfo of(const svc::FileFacts& facts) noexcept;
};

class LongShareReply {
public:
    LongShareReply() = default;

    explicit LongShareReply(DosError error) noexcept : error_(error) {}

    [[nodiscard]] DosError error() const noexcept { return error_; }

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept { return bytes_; }

    template <class Wire>
    void put(const Wire& value) {
        value.store(grown_by_(infra::ByteCount{sizeof(Wire)}).template first<sizeof(Wire)>());
    }

    void put(const LongInfo& info);
    void put_text(std::string_view text);

    void put_zeros(infra::ByteCount count) { (void)grown_by_(count); }

    void put_names(const DosEntry& entry);

private:
    [[nodiscard]] std::span<std::byte> grown_by_(infra::ByteCount count);

    std::vector<std::byte> bytes_{};
    DosError error_{DosError::None};
};

}
