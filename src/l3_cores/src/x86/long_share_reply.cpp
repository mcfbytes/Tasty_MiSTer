// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/long_share_reply.h"

#include <algorithm>
#include <string>

#include "cores/x86/dos_word.h"
#include "infra/utf16.h"

namespace mister::cores::x86 {

namespace {

[[nodiscard]] bool shown_as_it_is(std::string_view name) noexcept {
    constexpr std::string_view kBlankEnds = " .";
    constexpr std::string_view kRefused = "\"*:<>?\\|";
    constexpr char kFirstPrintable = ' ';
    if (name == "." || name == "..")
        return true;
    if (name.empty() || kBlankEnds.contains(name.back()))
        return false;
    return std::ranges::none_of(name, [kRefused](char c) {
        return static_cast<unsigned char>(c) < kFirstPrintable || kRefused.contains(c);
    });
}

}

LongInfo LongInfo::of(const svc::FileFacts& facts) noexcept {
    return LongInfo{
        .attr = facts.kind == svc::FileFacts::Kind::Dir ? kDosAttrDirectory : kDosAttrArchive,
        .stamp = DosStamp::clamped(facts.modified),
        .size = DosLong::at_most(facts.size)
    };
}

void LongShareReply::put(const LongInfo& info) {
    constexpr infra::ByteCount kAttrHigh{1};
    constexpr infra::ByteCount kUnused{2};
    put(info.attr);
    put_zeros(kAttrHigh);
    put(info.stamp);
    put_zeros(kUnused);
    put(info.size);
}

void LongShareReply::put_text(std::string_view text) {
    std::ranges::copy(
        std::as_bytes(std::span{text}),
        grown_by_(infra::ByteCount{text.size()}).begin()
    );
}

void LongShareReply::put_names(const DosEntry& entry) {
    constexpr std::size_t kDosNameField = 14;
    const std::string dos = entry.dos.dotted();
    put_text(dos);
    put_zeros(infra::ByteCount{kDosNameField - dos.size()});
    for (const char16_t unit : infra::utf16_of(shown_as_it_is(entry.host) ? entry.host : dos))
        put(DosWord{unit});
    put(DosWord{});
}

std::span<std::byte> LongShareReply::grown_by_(infra::ByteCount count) {
    const infra::ByteCount held{bytes_.size()};
    (held + count).resize_in(bytes_);
    return held.past_in(std::span{bytes_});
}

}
