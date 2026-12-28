// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_stamp.h"

#include <cstdio>

#include "build_commit.h"

#ifndef TASTY_HD_OSD
#define TASTY_HD_OSD 0
#endif
#define TASTY_STAMP_QUOTED(x) #x
#define TASTY_STAMP(x) TASTY_STAMP_QUOTED(x)

namespace mister::fw {

namespace {

constexpr char kBuildLine[] = "MISTER-BUILD 1 lang=c++"
                              " commit=" TASTY_BUILD_COMMIT " dirty=" TASTY_BUILD_DIRTY
                              " profile=" TASTY_BUILD_PROFILE " seat_checks=" TASTY_STAMP(
                                  0
                              ) " alloc_count=" TASTY_STAMP(0) " hd=" TASTY_STAMP(TASTY_HD_OSD);

}

std::string_view build_line() noexcept {
    return kBuildLine;
}

void print_build_line() noexcept {
    (void)std::fprintf(stderr, "%s\n", build_line().data());
}

}
