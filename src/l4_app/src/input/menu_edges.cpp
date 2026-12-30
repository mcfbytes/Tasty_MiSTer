// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/menu_edges.h"

#include "infra/xthread/diag_log.h"

namespace mister::app::input {

bool MenuEdges::push_ui_edge(const RawKeyEdge& e) {
    if (muted_)
        return true;
    if (ring_.push(e)) {

        pushed_.add();
        return true;
    }
    dropped_.add();
    diag_.appendf(
        "{\"t\":\"input_drop\",\"ring\":\"ui_keys\",\"cap\":%u,"
        "\"dropped\":%s,\"code\":%s,\"pressed\":%u}",
        static_cast<unsigned>(kMenuKeySlots),
        dropped_.text().c_str(),
        e.code.decimal_text().c_str(),
        static_cast<unsigned>(e.pressed)
    );
    return false;
}

bool MenuEdges::push_joy_menu_edge(const RawKeyEdge& e) {
    if (!push_ui_edge(e))
        return false;
    joy_edges_.add();
    return true;
}

}
