// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::fw {

struct Ground;
struct Wires;

struct MainCx {
    Ground& ground;
    Wires& wires;
};

}
