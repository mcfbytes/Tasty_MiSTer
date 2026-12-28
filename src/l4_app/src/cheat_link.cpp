// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/cheat_link.h"

#include "cores/cheat_sink.h"
#include "cores/core.h"
#include "proto/link/cheat_feed.h"
#include "proto/link/link_line.h"
#include "proto/link/wire.h"

namespace mister::app {

void CheatLink::content_loaded(
    proto::link::Wire& wire,
    cores::Core& core,
    const TxDigest& loaded
) noexcept {
    TASTY_SEAT_BODY(CheatLink);

    if (feed_.held()) {
        refusals_.add();
    } else if (!core.cheat_sink().apply(wire, {}, cores::CheatUnit{}, feed_)) {
        refusals_.add();
    } else if (feed_.held()) {
        feed_holds_.add();
    }
    blob_reader_.forget();
    digest_scratch_ = loaded;
    digest_cell_.publish(digest_scratch_);
}

bool CheatLink::apply_cheats_counted(proto::link::Wire& wire, const CheatCall& call) noexcept {
    TASTY_SEAT_BODY(CheatLink);
    if (!call.core) {
        refusals_.add();
        return false;
    }

    if (call.fio_held || feed_.held()) {
        refusals_.add();
        return false;
    }
    if (!blob_reader_.take_if_changed(blob_, blob_scratch_)) {

        refusals_.add();
        return true;
    }
    cores::ICheatSink& sink = call.core->cheat_sink();

    if (!sink.apply(wire, blob_scratch_.body(), blob_scratch_.unit, feed_)) {
        refusals_.add();
        return false;
    }
    if (feed_.held())
        feed_holds_.add();
    applies_.add();
    return true;
}

void CheatLink::resume_feed(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY(CheatLink);
    if (!feed_.held())
        return;

    if (!feed_.resume(wire.port()))
        refusals_.add();
    if (!feed_.held())
        wire.line().release(proto::link::LinkLine::Window::Cheats);
    wire.line().note(wire.port(), proto::link::LinkLine::Word::Download);
}

void CheatLink::abandon_feed(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY(CheatLink);
    feed_.abandon(wire.port());
    wire.line().release(proto::link::LinkLine::Window::Cheats);
    wire.line().note(wire.port(), proto::link::LinkLine::Word::Download);
}

}
