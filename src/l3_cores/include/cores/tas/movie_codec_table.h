// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "cores/tas/movie_codec.h"
#include "infra/opt_ref.h"

namespace mister::cores::tas {

[[nodiscard]] infra::OptRef<const MovieCodec> movie_codec_for(
    std::string_view conf_str_name,
    std::string_view movie_path
) noexcept;

}
