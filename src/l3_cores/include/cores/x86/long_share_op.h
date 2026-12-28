// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace mister::cores::x86 {

enum class LongShareOp : std::uint8_t {
    Info = 0x40,
    Rmdir = 0x41,
    Mkdir = 0x43,
    Chdir = 0x45,
    SetSize = 0x49,
    SetTime = 0x4E,
    GetAttr = 0x4F,
    Rename = 0x51,
    Delete = 0x53,
    HandleInfo = 0x54,
    HandleTime = 0x55,
    FindFirst = 0x5B,
    FindNext = 0x5C,
    FindClose = 0x5D,
    Names = 0x60,
    Open = 0x6E,
};

[[nodiscard]] constexpr std::optional<LongShareOp> long_share_op_of(std::byte code) noexcept {
    switch (static_cast<LongShareOp>(code)) {
        case LongShareOp::Info:
            return LongShareOp::Info;
        case LongShareOp::Rmdir:
            return LongShareOp::Rmdir;
        case LongShareOp::Mkdir:
            return LongShareOp::Mkdir;
        case LongShareOp::Chdir:
            return LongShareOp::Chdir;
        case LongShareOp::SetSize:
            return LongShareOp::SetSize;
        case LongShareOp::SetTime:
            return LongShareOp::SetTime;
        case LongShareOp::GetAttr:
            return LongShareOp::GetAttr;
        case LongShareOp::Rename:
            return LongShareOp::Rename;
        case LongShareOp::Delete:
            return LongShareOp::Delete;
        case LongShareOp::HandleInfo:
            return LongShareOp::HandleInfo;
        case LongShareOp::HandleTime:
            return LongShareOp::HandleTime;
        case LongShareOp::FindFirst:
            return LongShareOp::FindFirst;
        case LongShareOp::FindNext:
            return LongShareOp::FindNext;
        case LongShareOp::FindClose:
            return LongShareOp::FindClose;
        case LongShareOp::Names:
            return LongShareOp::Names;
        case LongShareOp::Open:
            return LongShareOp::Open;
    }
    return std::nullopt;
}

}
