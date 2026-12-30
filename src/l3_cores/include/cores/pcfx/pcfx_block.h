// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <optional>

#include "infra/affine.h"
#include "proto/types.h"
#include "svc/disc/track.h"

namespace mister::cores::pcfx {

inline constexpr std::size_t kSectorBytes = svc::disc::kRawFrameBytes;
inline constexpr std::size_t kBlockBytes = svc::disc::kFullFrameBytes;
inline constexpr proto::BlockSize kBlockSize{svc::disc::kFullFrameBytes};

inline constexpr std::chrono::milliseconds kSaveQuiet{500};

inline constexpr proto::BlockCount kLeadIn = svc::disc::kRedBookPregap;

[[nodiscard]] constexpr proto::Lba absolute_lba(proto::Lba program) noexcept {
    return program + kLeadIn;
}

[[nodiscard]] constexpr std::optional<proto::Lba> program_lba(proto::Lba absolute) noexcept {
    if (absolute < absolute_lba(proto::Lba{}))
        return std::nullopt;
    return absolute - kLeadIn;
}

[[nodiscard]] constexpr proto::Lba index0_of(const svc::disc::Track& t) noexcept {
    const proto::BlockCount gap = t.pregap_in_file == proto::BlockCount{} ? t.pregap
                                                                          : t.pregap_in_file;
    return proto::Lba{} + infra::affine::saturating_sub(t.start - proto::Lba{}, gap);
}

static_assert(kBlockBytes == 2448 && kSectorBytes == 2352, "pcfx_cd.h: PCFX_CD_BLOCK");
static_assert(program_lba(proto::Lba{150}) == proto::Lba{0} && !program_lba(proto::Lba{149}));

}
