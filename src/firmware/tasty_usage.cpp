// SPDX-License-Identifier: GPL-3.0-or-later
#include "tasty_usage.h"

#include <cstdio>

namespace mister::fw {

void tasty_print_usage(std::FILE* out) noexcept {
    std::fprintf(
        out,
        "usage: tasty play <movie> [--rom <file>] [options]\n"
        "       tasty info <movie>\n"
        "       tasty check <movie> --rom <file>\n"
        "       tasty status | stop\n"
        "       tasty rec start|stop [--record <path>]\n"
        "play options:\n"
        "  --rom <file>         ROM file (default: search /media/fat/games by checksum)\n"
        "  --core <rbf>         the core to load (default: the movie's system)\n"
        "  --lead <frames>      shift the whole movie by N frames\n"
        "  --phase <us>         pad write delay from vsync (default: half a frame)\n"
        "  --stop-at <frame>    play movie frames 0 to N-1, then end there\n"
        "  --loop               play the movie again each time it ends, until tasty stop;\n"
        "                       not with --record\n"
        "  --ram-init zero|ff|random\n"
        "                       NES RAM Clear for this run; other cores are refused\n"
        "  --save <file>        start the game's battery save as a copy of this file;\n"
        "                       without it the run's save starts empty. Your own saves\n"
        "                       are never opened or written\n"
        "  --linger <seconds>   wait after the last input before the menu (default 30)\n"
        "  --stay               never return to the menu on its own\n"
        "  --strict             refuse when a core setting differs from the movie's,\n"
        "                       or when direct_video is on, instead of setting it\n"
        "                       for this run\n"
        "  --no-splash          skip the logo\n"
        "  --vsync-adjust 0|1   scaler mode for the session\n"
        "  --record <dir>|<name>.avi\n"
        "                       record the run; a .avi name is the file stem\n"
        "  --codec cscd|zmbv    video codec (default cscd)\n"
        "  --motion auto|off|small|full\n"
        "                       zmbv motion search (default auto); zmbv only\n"
        "  --scale auto|native|half\n"
        "                       auto halves if the encode will not fit;\n"
        "                       native stays full; half starts halved\n"
        "  --every <n>          one AVI frame per n core frames (default 1);\n"
        "                       each kept frame lasts n core-frame times\n"
        "  --from <frame>       first movie frame kept in the AVI\n"
        "  --to <frame>         first movie frame left out of the AVI\n"
        "  --segment <size>     roll the AVI at this size, 16M..2G (default 1G)\n"
        "  --hashes             accepted; an AVI always writes the hash log beside it\n"
        "  --hashes-only        hash log only, no video\n"
        "The hash log lists every core frame. AVI frame N of segment S is the\n"
        "row whose segment and avi_frame columns are S and N; -1 was hashed\n"
        "and not written. The hash is the core picture, not the AVI picture.\n"
    );
}

}
