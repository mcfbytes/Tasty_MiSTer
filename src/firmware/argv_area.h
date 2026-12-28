// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::fw {

struct ArgvArea {
    int argc;
    char** argv;
    char** env;
};

}
