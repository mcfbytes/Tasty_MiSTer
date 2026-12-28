// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/cdda_egress.h"

#include "infra/span_cut.h"

#include <algorithm>

namespace mister::cores::ide {

bool CddaEgress::stage(AtapiDrive& drive) noexcept {
    TASTY_SEAT_BODY(CddaEgress);
    sent_ = kSpent;
    if (!drive.play_frame(std::span{frame_}))
        return false;
    level_(drive.volumes());
    sent_ = infra::ByteOffset{};
    return true;
}

std::optional<CddaEgress::Piece> CddaEgress::next() noexcept {
    TASTY_SEAT_BODY(CddaEgress);
    if (!pending())
        return std::nullopt;
    const std::span<const std::byte> bytes = infra::affine::first_clamped(
        infra::affine::from(std::span<const std::byte>{frame_}, sent_),
        kPiece
    );
    sent_ += infra::ByteCount{bytes.size()};
    return Piece{.bytes = bytes, .last = !pending()};
}

void CddaEgress::level_(AtapiDrive::Volumes volumes) noexcept {
    if (volumes == AtapiDrive::Volumes{})
        return;
    constexpr std::size_t kSample = kSampleBytes.size();

    for (std::span<std::byte> rest{frame_}; kPairBytes.fits_in(rest);
         rest = kPairBytes.past_in(rest)) {
        volumes.port1.apply(rest.first<kSample>());
        volumes.port0.apply(rest.subspan<kSample, kSample>());
    }
}

}
