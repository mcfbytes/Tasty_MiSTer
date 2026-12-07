// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::svc {

struct TextLines {
    char* pos;
    char* end;

    const char* next() {
        while (pos < end) {
            char* st = pos;
            while (pos < end && *pos != '\0' && *pos != '\r' && *pos != '\n')
                ++pos;
            *pos = '\0';
            while (*st == ' ' || *st == '\t')
                ++st;
            if (*st == '#' || *st == ';' || *st == '\0') {
                ++pos;
            } else {
                return st;
            }
        }
        return nullptr;
    }
};

}
