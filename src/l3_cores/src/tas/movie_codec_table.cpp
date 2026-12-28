// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/movie_codec_table.h"

#include <array>
#include <span>
#include <string_view>

#include "cores/tas/megadrive_bk2_format.h"
#include "cores/tas/megadrive_gmv_format.h"
#include "cores/tas/megadrive_movie_codec.h"
#include "cores/tas/nes_bk2_codec.h"
#include "cores/tas/nes_fm2_codec.h"
#include "cores/tas/nes_movie_codec.h"
#include "cores/tas/psx_bk2_format.h"
#include "cores/tas/psx_movie_codec.h"
#include "cores/tas/snes_bk2_codec.h"
#include "cores/tas/snes_lsmv_codec.h"
#include "cores/tas/snes_movie_codec.h"
#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "movie_codec_rows.h"

namespace mister::cores::tas {
namespace {

constexpr NesMovieCodec kNesCore{};
constexpr NesFm2Codec kNesFm2Format{};
constexpr NesBk2Codec kNesBk2Format{};
constexpr SnesMovieCodec kSnesCore{};
constexpr SnesLsmvCodec kSnesLsmvFormat{};
constexpr SnesBk2Codec kSnesBk2Format{};
constexpr MegaDriveMovieCodec kMegaDriveCore{};
constexpr MegaDriveBk2Format kMegaDriveBk2Format{};
constexpr MegaDriveGmvFormat kMegaDriveGmvFormat{};
constexpr PsxMovieCodec kPsxCore{};
constexpr PsxBk2Format kPsxBk2Format{};

constexpr std::array<MovieCodecRow, 7> kMovieCodecs{{
    {"NES", "fm2", "", "", {kNesCore, kNesFm2Format}},
    {"NES", "bk2", NesBk2Codec::kPlatformName, "NES", {kNesCore, kNesBk2Format}},
    {"SNES", "lsmv", "", "", {kSnesCore, kSnesLsmvFormat}},
    {"SNES", "bk2", SnesBk2Codec::kPlatformName, "SNES", {kSnesCore, kSnesBk2Format}},
    {"MegaDrive",
     "bk2",
     MegaDriveBk2Format::kPlatformName,
     "Genesis",
     {kMegaDriveCore, kMegaDriveBk2Format}},
    {"MegaDrive", "gmv", "", "", {kMegaDriveCore, kMegaDriveGmvFormat}},
    {"PSX", "bk2", PsxBk2Format::kPlatformName, "PSX", {kPsxCore, kPsxBk2Format}},
}};

consteval bool platform_column_holds() {
    for (const MovieCodecRow& r : kMovieCodecs) {
        const bool is_bk2 = r.ext == "bk2";
        if (is_bk2 != !r.bk2_platform.empty())
            return false;
        if (is_bk2 != !r.display_name.empty())
            return false;
    }
    return true;
}

static_assert(
    platform_column_holds(),
    "a .bk2 row carries its format's Platform value and its console's display name, and "
    "no other row carries either"
);

}

std::span<const MovieCodecRow> movie_codec_rows() noexcept {
    return kMovieCodecs;
}

infra::OptRef<const MovieCodec> movie_codec_for(
    std::string_view conf_str_name,
    std::string_view movie_path
) noexcept {
    const std::string_view ext = infra::extension_bare(movie_path);
    for (const MovieCodecRow& r : movie_codec_rows()) {
        if (r.name == conf_str_name && infra::ieq(r.ext, ext))
            return infra::OptRef<const MovieCodec>{r.codec};
    }
    return {};
}

const MovieCodecRow* unique_row_for_ext(std::string_view movie_path) noexcept {
    const std::string_view ext = infra::extension_bare(movie_path);
    const MovieCodecRow* found = nullptr;
    unsigned n = 0;
    for (const MovieCodecRow& r : movie_codec_rows()) {
        if (!infra::ieq(r.ext, ext))
            continue;
        found = &r;
        ++n;
    }
    return n == 1 ? found : nullptr;
}

}
