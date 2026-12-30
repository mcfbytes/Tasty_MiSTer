// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/slot_doors.h"

#include <cstdint>
#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/demand_status.h"

namespace mister::proto {

namespace {

template <class F>
void each_slot(F&& f) noexcept {
    for (std::uint8_t i = 0; i < kBlockSlots; ++i)
        f(SlotIndex{i});
}

}

SlotDesk::SlotDesk(SlotDoorCells& cells, xthread::WakeFlag::Kicker io_wake) noexcept
    : io_wake_(io_wake) {
    for (std::uint8_t i = 0; i < kBlockSlots; ++i)
        places_[SlotIndex{i}].end = cells[SlotIndex{i}].viewer();
}

void SlotDesk::bind(BuildGeneration session) noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    clear_all();
    session_ = session;
}

bool SlotDesk::quiet(BlockSlotMask slots, os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    if (!bound())
        return true;
    bool all = true;
    bool shut = false;
    for (std::uint8_t i = 0; i < kBlockSlots; ++i) {
        const SlotIndex slot{i};
        if (!slots.contains(slot))
            continue;
        Place& p = places_[slot];
        if (p.door.state == SlotDoor::State::Empty)
            continue;
        if (p.door.state != SlotDoor::State::Held) {
            shut_(p, now);
            shut = true;
        }
        if (!idle_(p, now))
            all = false;
    }
    if (shut)
        io_wake_.kick();

    asked_ = all ? asked_.minus(slots) : asked_.united(slots);
    return all;
}

void SlotDesk::shut_(Place& p, os::RawMonotonicClock::time_point now) noexcept {
    SlotDoor door = p.door;
    door.gen = door.gen.next();
    door.state = SlotDoor::State::Held;
    p.due = os::Deadline::at_point(now + kBound);
    publish_(p, door);
}

bool SlotDesk::idle_(Place& p, os::RawMonotonicClock::time_point now) noexcept {
    look_(p);
    if (p.floor.seen == p.door.gen && !p.floor.busy)
        return true;
    if (p.floor.gone == session_)
        return true;
    if (!p.due)
        return true;
    if (!p.due->expired_at(now))
        return false;
    p.due.reset();
    expiries_.add();
    return true;
}

void SlotDesk::look_(Place& p) noexcept {
    if (const std::optional<SlotFloor> heard = p.end.take())
        p.floor = *heard;
}

void SlotDesk::publish_(Place& p, const SlotDoor& door) noexcept {
    p.door = door;
    p.end.want(door);
}

void SlotDesk::show(SlotIndex slot, SlotDoor door) noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    if (!bound() || asked_.contains(slot))
        return;
    Place& p = places_[slot];
    const bool was_empty = p.door.state == SlotDoor::State::Empty;
    if (was_empty && door.state == SlotDoor::State::Empty)
        return;

    door.gen = was_empty ? p.door.gen.next() : p.door.gen;
    if (door.state != SlotDoor::State::Empty)
        door.run = p.run;
    publish_(p, door);
}

void SlotDesk::shown() noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    asked_ = {};
}

void SlotDesk::clear_all() noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    bool moved = false;
    for (Place& p : places_) {
        if (p.door.state == SlotDoor::State::Empty)
            continue;
        publish_(p, SlotDoor{.gen = p.door.gen.next()});
        moved = true;
    }
    asked_ = {};
    if (moved)
        io_wake_.kick();
}

void SlotDesk::note_move(SlotIndex slot, os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    if (!bound())
        return;
    Place& p = places_[slot];
    if (p.door.state == SlotDoor::State::Empty || p.door.state == SlotDoor::State::Held)
        return;
    open_moves_.add();
    shut_(p, now);
    io_wake_.kick();
}

void SlotDesk::start_run(SlotIndex slot) noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    Place& p = places_[slot];
    p.run = p.run.next();
}

std::optional<FileSize> SlotDesk::read_run(SlotIndex slot) noexcept {
    TASTY_SEAT_BODY(SlotDesk);
    if (!bound())
        return std::nullopt;
    Place& p = places_[slot];
    look_(p);
    if (p.door.state == SlotDoor::State::Empty || p.floor.run != p.run)
        return FileSize{};
    return p.floor.read_run;
}

SlotFloors::SlotFloors(SlotDoorCells& cells, infra::OptRef<xthread::WakeFlag> activity) noexcept
    : activity_(activity) {
    for (std::uint8_t i = 0; i < kBlockSlots; ++i)
        places_[SlotIndex{i}].end = cells[SlotIndex{i}].server();
}

bool SlotFloors::enter(BuildGeneration session) noexcept {
    TASTY_SEAT_BODY(SlotFloors);

    if (!session.built() || session == left_)
        return false;
    session_ = session;
    for (Place& p : places_)
        p.floor.gone = {};
    return true;
}

void SlotFloors::leave() noexcept {
    TASTY_SEAT_BODY(SlotFloors);
    if (!session_.built())
        return;
    left_ = session_;
    session_ = {};
    for (Place& p : places_) {
        p.use = Use::None;
        p.floor.busy = false;
        p.floor.gone = left_;
        p.end.publish(p.floor);
    }
}

void SlotFloors::look() noexcept {
    TASTY_SEAT_BODY(SlotFloors);
    for (Place& p : places_) {
        p.door = p.end.demand();
        if (p.door.gen == p.floor.seen && p.door.run == p.floor.run)
            continue;
        p.floor.seen = p.door.gen;
        if (p.door.run != p.floor.run) {
            p.floor.run = p.door.run;
            p.floor.read_run = {};
        }
        p.end.publish(p.floor);
    }
}

void SlotFloors::begin(SlotIndex slot, Use use) noexcept {
    TASTY_SEAT_BODY(SlotFloors);
    Place& p = places_[slot];
    p.use = use;
    p.floor.busy = use != Use::None;
    p.end.publish(p.floor);
    if (activity_)
        activity_->request();
}

void SlotFloors::end(SlotIndex slot) noexcept {
    TASTY_SEAT_BODY(SlotFloors);
    Place& p = places_[slot];
    if (p.use == Use::None)
        return;
    p.use = Use::None;
    p.floor.busy = false;
    p.end.publish(p.floor);
}

void SlotFloors::note_read(
    SlotIndex slot,
    RunGen taken,
    BlockSize block_size,
    infra::affine::Run<Lba> read
) noexcept {
    TASTY_SEAT_BODY(SlotFloors);
    Place& p = places_[slot];
    if (taken != p.floor.run)
        return;
    const FileSize run = run_after(p.floor.read_run, block_size, read);
    if (run == p.floor.read_run)
        return;
    p.floor.read_run = run;
    p.end.publish(p.floor);
}

bool SlotFloors::write_open() const noexcept {
    TASTY_SEAT_BODY(SlotFloors);
    for (const Place& p : places_)
        if (p.use == Use::Write)
            return true;
    return false;
}

bool SlotFloors::answer_owed() const noexcept {
    TASTY_SEAT_BODY(SlotFloors);
    for (const Place& p : places_)
        if (p.door.state == SlotDoor::State::Held && p.use != Use::None)
            return true;
    return false;
}

SlotDoors::SlotDoors(
    xthread::WakeRef<SeatTag::Io> io_wake,
    infra::OptRef<xthread::WakeFlag> activity
) noexcept
    : desk_(cells_, io_wake.flag().kicker()),
      floors_(cells_, activity) {}

}

namespace mister::infra::xthread {

template class DemandViewer<proto::SlotDoor, seat_owner::RT, proto::SlotFloor, seat_owner::Io>;
template class DemandServer<proto::SlotDoor, seat_owner::RT, proto::SlotFloor, seat_owner::Io>;
template class DemandStatus<proto::SlotDoor, seat_owner::RT, proto::SlotFloor, seat_owner::Io>;

}
