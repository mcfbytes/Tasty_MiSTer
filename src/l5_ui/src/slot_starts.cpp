// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/slot_starts.h"

namespace mister::ui {

std::string_view SlotStarts::get(proto::BindGeneration gen, proto::FileRowId row) const noexcept {
    TASTY_SEAT_BODY(SlotStarts);
    if (gen != gen_)
        return {};
    for (const Slot& s : slots_)
        if (s.row == row)
            return s.path;
    return {};
}

void SlotStarts::set(proto::BindGeneration gen, proto::FileRowId row, std::string_view path) {
    TASTY_SEAT_BODY(SlotStarts);
    if (gen != gen_) {
        slots_.clear();
        gen_ = gen;
    }
    for (Slot& s : slots_) {
        if (s.row == row) {
            s.path = path;
            return;
        }
    }
    slots_.push_back(Slot{.row = row, .path = std::string{path}});
}

void SlotStarts::forget(proto::BindGeneration gen, proto::FileRowId row) noexcept {
    TASTY_SEAT_BODY(SlotStarts);
    if (gen != gen_)
        return;
    for (Slot& s : slots_)
        if (s.row == row)
            s.path.clear();
}

}
