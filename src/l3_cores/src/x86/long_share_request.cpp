// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/long_share_request.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "cores/x86/dos_long.h"
#include "cores/x86/dos_word.h"
#include "infra/byte_offset.h"
#include "infra/endian.h"
#include "infra/span_cut.h"
#include "infra/utf16.h"

namespace mister::cores::x86 {

namespace {

constexpr infra::ByteOffset kKeyAt{0};
constexpr infra::ByteOffset kSizeAt{4};
constexpr infra::ByteOffset kHandleStampAt{2};
constexpr infra::ByteOffset kPathStampAt{0};
constexpr infra::ByteOffset kStampedPathAt{4};
constexpr infra::ByteOffset kIncludeAt{0};
constexpr infra::ByteOffset kRequireAt{1};
constexpr infra::ByteOffset kDosNamesOnlyAt{2};
constexpr infra::ByteOffset kPatternAt{4};
constexpr infra::ByteOffset kAfterAt{2};
constexpr infra::ByteOffset kActionAt{0};
constexpr infra::ByteOffset kModeAt{2};
constexpr infra::ByteOffset kOpenPathAt{4};

struct Taken {
    LongPath path{};
    std::span<const std::byte> rest{};
};

[[nodiscard]] std::optional<char16_t> decode(std::span<const std::byte> bytes) noexcept {
    if (bytes.size() < sizeof(char16_t))
        return std::nullopt;
    return static_cast<char16_t>(infra::load_le<std::uint16_t>(bytes.first<sizeof(char16_t)>()));
}

[[nodiscard]] Taken take_path(std::span<const std::byte> payload) {
    std::u16string units;
    while (const std::optional<char16_t> unit = decode(payload)) {
        payload = payload.subspan(sizeof(char16_t));
        if (*unit == u'\0')
            break;
        units.push_back(*unit);
    }
    return Taken{.path = LongPath::of(infra::utf8_of(units)), .rest = payload};
}

[[nodiscard]] DosAttr attr_at(std::span<const std::byte> payload, infra::ByteOffset at) noexcept {
    const std::span<const std::byte> rest = infra::affine::from_clamped(payload, at);
    return rest.empty() ? DosAttr{} : DosAttr::of(rest.front());
}

}

LongShareRequest::Action LongShareRequest::Action::of(std::span<const std::byte> bytes) noexcept {
    const DosWord word = DosWord::decode(bytes);
    const Field::Value existing{kExisting.get(word.v)};
    return Action{
        .if_there = existing == kRefuse ? IfThere::Refuse
            : existing == kEmpty        ? IfThere::Empty
                                        : IfThere::Open,
        .if_missing = kCreate.test(word.v) ? IfMissing::Create : IfMissing::Refuse
    };
}

LongShareRequest LongShareRequest::decode(LongShareOp op, std::span<const std::byte> payload) {
    const auto from = [payload](infra::ByteOffset at) {
        return infra::affine::from_clamped(payload, at);
    };
    LongShareRequest r;
    r.op = op;
    switch (op) {
        case LongShareOp::Info:
            break;
        case LongShareOp::Rmdir:
        case LongShareOp::Mkdir:
        case LongShareOp::Chdir:
        case LongShareOp::GetAttr:
        case LongShareOp::Delete:
        case LongShareOp::Names:
            r.path = take_path(payload).path;
            break;
        case LongShareOp::Rename: {
            Taken source = take_path(payload);
            r.path = std::move(source.path);
            r.target = take_path(source.rest).path;
            break;
        }
        case LongShareOp::SetSize:
            r.file = ShareFileKey::decode(from(kKeyAt));
            if (const auto word = from(kSizeAt); word.size() >= sizeof(DosLong)) {
                r.size = DosLong::decode(word).size();
            }
            break;
        case LongShareOp::SetTime:
            r.stamp = DosStamp::decode(from(kPathStampAt));
            r.path = take_path(from(kStampedPathAt)).path;
            break;
        case LongShareOp::HandleInfo:
            r.file = ShareFileKey::decode(from(kKeyAt));
            break;
        case LongShareOp::HandleTime:
            r.file = ShareFileKey::decode(from(kKeyAt));
            r.stamp = DosStamp::decode(from(kHandleStampAt));
            break;
        case LongShareOp::FindFirst:
            r.wanted = Wanted{
                .include = attr_at(payload, kIncludeAt),
                .require = attr_at(payload, kRequireAt)
            };
            r.over = DosWord::decode(from(kDosNamesOnlyAt)) == DosWord{}
                ? LongPattern::Over::BothNames
                : LongPattern::Over::DosNames;
            r.path = take_path(from(kPatternAt)).path;
            break;
        case LongShareOp::FindNext:
            r.find = ShareFindKey::decode(from(kKeyAt));
            r.after = DosCursor::decode_after(from(kAfterAt));
            break;
        case LongShareOp::FindClose:
            r.find = ShareFindKey::decode(from(kKeyAt));
            break;
        case LongShareOp::Open:
            r.action = Action::of(from(kActionAt));
            r.mode = DosOpenMode::decode(from(kModeAt));
            r.path = take_path(from(kOpenPathAt)).path;
            break;
    }
    return r;
}

}
