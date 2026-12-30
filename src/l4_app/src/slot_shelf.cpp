// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/slot_shelf.h"

#include <optional>

#include "infra/opt_ref.h"
#include "infra/path_parts.h"
#include "svc/vfs.h"

namespace mister::app {

void SlotShelf::reset(
    const proto::ConfStr& cs,
    proto::BindGeneration conf_gen,
    const RememberedStem& stem
) {
    TASTY_SEAT_BODY(SlotShelf);
    held_.conf_gen = conf_gen;
    held_.slots.fill(std::nullopt);
    auto place = held_.slots.begin();
    for (const proto::ConfStrEntry& e : cs.file_slots().rows()) {
        if (place == held_.slots.end())
            break;
        const proto::FileRowId row = e.file_row();
        if (held_.holding(row))
            continue;
        *place = SlotHolding{
            .row = row,
            .remembered = !stem.empty() && !read_remembered_path(vfs_, stem, row).empty()
        };
        ++place;
    }
    cell_.publish(held_);
}

void SlotShelf::hold(
    proto::FileRowId row,
    SlotSource source,
    std::string_view path,
    const RememberedStem& stem
) {
    TASTY_SEAT_BODY(SlotShelf);
    const infra::OptRef<const SlotHolding> held = held_.holding(row);
    if (!held)
        return;
    SlotHolding next = *held;
    next.source = source;
    next.read_only = false;
    next.name.clear();
    if (source != SlotSource::Empty)
        (void)next.name.assign(infra::basename(path));
    place_(next, stem);
}

void SlotShelf::put_back(const SlotHolding& before, const RememberedStem& stem) {
    TASTY_SEAT_BODY(SlotShelf);
    if (held_.holding(before.row))
        place_(before, stem);
}

void SlotShelf::place_(SlotHolding next, const RememberedStem& stem) {
    next.remembered = !stem.empty() && !read_remembered_path(vfs_, stem, next.row).empty();
    held_ = held_.with(next);
    cell_.publish(held_);
}

void SlotShelf::settle(const MountAsk& ask, bool held, const RememberedStem& stem) {
    TASTY_SEAT_BODY(SlotShelf);
    const proto::FileRowId row = proto::FileRowId::mount(ask.index);
    if (held)
        hold(row, ask.source, ask.path.view(), stem);
    else
        hold(row, SlotSource::Empty, {}, stem);
}

}
