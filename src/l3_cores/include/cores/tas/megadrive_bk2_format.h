// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "cores/tas/i_movie_format.h"
#include "cores/tas/megadrive_movie_codec.h"
#include "cores/tas/movie_facts.h"
#include "cores/tas/movie_frame.h"
#include "cores/types.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::cores::tas {

class MegaDriveBk2Format : public IMovieFormat {
    TASTY_SEAT_EXEMPT(boot);

public:
    using Pad = MegaDriveMovieCodec::Pad;
    using Sys = MegaDriveMovieCodec::Sys;
    using Layout = MegaDriveMovieCodec::Layout;

    struct PadName {
        std::string_view name;
        char mnemonic;
        JoyBit bit;
    };

    static constexpr std::array<PadName, 12> kPadNames{
        {{"Up", 'U', 3},
         {"Down", 'D', 2},
         {"Left", 'L', 1},
         {"Right", 'R', 0},
         {"A", 'A', 4},
         {"B", 'B', 5},
         {"C", 'C', 6},
         {"Start", 'S', 7},
         {"X", 'X', 9},
         {"Y", 'Y', 10},
         {"Z", 'Z', 11},
         {"Mode", 'M', 8}}
    };

    [[nodiscard]] static constexpr std::span<const PadName> columns_of(Pad p) noexcept {
        constexpr std::size_t kThreeButtonBits = 8;
        constexpr std::size_t kSixButtonBits = 12;
        return std::span<const PadName>(kPadNames).first(
            p == Pad::Six         ? kSixButtonBits
                : p == Pad::Three ? kThreeButtonBits
                                  : 0u
        );
    }

    static constexpr std::string_view kPlatformName = "GEN";

    static constexpr ReplayLead kGpgxLead{-3};

    static constexpr ReplayLead kGensLead{-2};

    [[nodiscard]] infra::OptRef<const MovieArchiveFormat> archive() const noexcept override;
    [[nodiscard]] bool starts_log(std::string_view line) const noexcept override;
    [[nodiscard]] bool ends_log(std::string_view line) const noexcept override;
    [[nodiscard]] Ex<MovieFacts> header_line(
        std::string_view line,
        const MovieFacts& so_far
    ) const noexcept override;
    [[nodiscard]] Ex<void> finish_header(const MovieFacts& f) const noexcept override;
    [[nodiscard]] Ex<MovieFrame> frame(
        std::string_view line,
        const MovieFacts& f
    ) const noexcept override;

    [[nodiscard]] ReplayLead default_lead(const MovieFacts& f) const noexcept override;

    [[nodiscard]] std::optional<DigestSpan> rom_digest_span(
        std::span<const std::uint8_t> head,
        proto::FileSize size
    ) const noexcept override;
};

consteval bool megadrive_pad_bits_are_a_permutation() {
    proto::JoyMask seen{};
    for (const MegaDriveBk2Format::PadName& p : MegaDriveBk2Format::kPadNames)
        seen = seen.with(p.bit.mask());
    return seen == proto::JoyMask{0xFFFu};
}

static_assert(
    megadrive_pad_bits_are_a_permutation(),
    "the BK2 Genesis pad map is a permutation of JoyMask bits 0-11"
);

}
