// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/share_page.h"

#include <cstdint>
#include <utility>

#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::app {

namespace {

constexpr hal::WordOffset kRequestWord{0};

constexpr hal::HalfwordOffset kAcknowledgement{1};
constexpr infra::ByteCount kWord{sizeof(std::uint32_t)};
constexpr infra::ByteCount kOneByte{1};

}

SharePage::SharePage(hal::FpgaMemory page) noexcept : page_(std::move(page)) {}

infra::ByteCount SharePage::size() const noexcept {
    TASTY_SEAT_BODY(SharePage);
    return infra::ByteCount{page_.region().len};
}

cores::MailboxWord SharePage::request_word() const noexcept {
    TASTY_SEAT_BODY(SharePage);
    return cores::MailboxWord{page_.load_acquire(kRequestWord)};
}

void SharePage::read(infra::ByteOffset at, std::span<std::byte> into) const noexcept {
    TASTY_SEAT_BODY(SharePage);
    if (const auto got = page_.read_at(at, into); !got)
        fatal(got.error(), "SharePage: a read outside the page");
}

void SharePage::write(infra::ByteOffset at, std::span<const std::byte> from) noexcept {
    TASTY_SEAT_BODY(SharePage);
    const infra::ByteCount whole = kWord * (infra::ByteCount{from.size()} / kWord);
    if (!whole.empty())
        put_(at, whole.first_in(from));
    infra::ByteOffset next = at + whole;
    for (std::span<const std::byte> rest = whole.past_in(from); !rest.empty();
         rest = kOneByte.past_in(rest)) {
        put_(next, kOneByte.first_in(rest));
        next += kOneByte;
    }
}

void SharePage::acknowledge(cores::MailboxReqId id) noexcept {
    TASTY_SEAT_BODY(SharePage);
    page_.store_release(kAcknowledgement, id.wire());
}

void SharePage::put_(infra::ByteOffset at, std::span<const std::byte> from) noexcept {
    if (const auto put = page_.write_at(at, from); !put)
        fatal(put.error(), "SharePage: a write outside the page");
}

}
