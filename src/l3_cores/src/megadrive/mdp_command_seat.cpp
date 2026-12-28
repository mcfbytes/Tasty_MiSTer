// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/megadrive/mdp_command_seat.h"

#include <algorithm>

#include "hal/selected.h"
#include "infra/prelude.h"

namespace mister::cores::megadrive::mdp {

void CommandSeat::rearm(std::string_view path, IPcmFeed& fd) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    feed_arms_.add();

    play_.stranded();
    paused_ = false;
    current_track_.reset();

    SheetAct next{};
    (void)next.name.assign(path);
    sheet_.arm(mint_(), next);
    retry_feed_(fd);
}

void CommandSeat::retry_feed_(IPcmFeed& fd) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    if (!sheet_.owed())
        return;
    if (!fd.ready_for_source()) {
        feed_deferrals_.add();
        return;
    }
    const std::string_view name = sheet_.act().name.view();
    if (auto r = fd.set_sheet(name); !r) {
        feed_refusals_.add();
        sheet_.declined();
        return;
    }
    sheet_.answered();
}

CommandSeat::Status CommandSeat::Status::of(Words w) noexcept {
    Status s{};
    const std::uint8_t track_byte = w.track_flags.high_byte();

    if (track_byte != 0)
        s.track = svc::TrackNumber::truncating(track_byte);
    s.flags = md::CmdFlags::of_word(w.track_flags);
    s.fade = w.fade_volume.high_byte();

    s.volume = w.fade_volume.low_byte();
    return s;
}

std::optional<CommandSeat::Status> CommandSeat::read_status_(hal::ISpiTransport& link) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    hal::Selected cs(link, hal::ChipSelect::Io);
    const auto w0 = link.transfer(hal::LinkWord{kCmdStatus});
    if (!w0) {
        wire_faults_.add();
        return std::nullopt;
    }
    const auto w1 = link.transfer(hal::LinkWord{0});
    if (!w1) {
        wire_faults_.add();
        return std::nullopt;
    }
    status_reads_.add();
    return Status::of({.track_flags = *w0, .fade_volume = *w1});
}

void CommandSeat::send_ack_(
    hal::ISpiTransport& link,
    std::optional<svc::TrackNumber> track,
    bool playing
) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    hal::Selected cs(link, hal::ChipSelect::Io);
    if (auto r = link.transfer(hal::LinkWord{kCmdAck}); !r) {
        wire_faults_.add();
        return;
    }
    constexpr hal::LinkWord kPlaying{1};
    constexpr hal::LinkWord kPaused{0};
    const hal::LinkWord base = playing ? kPlaying : kPaused;
    const hal::LinkWord word = track ? track->in_high_byte(base) : base;
    if (auto r = link.transfer(word); !r) {
        wire_faults_.add();
        return;
    }
    acks_.add();
}

void CommandSeat::pump_(hal::ISpiTransport& link, IPcmFeed& fd) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    const PcmFeedState s = fd.state();
    if (!s.playing || paused_)
        return;
    PcmRingPoint read_point{};
    {
        hal::Selected cs(link, hal::ChipSelect::Io);
        const auto rd = link.transfer(hal::LinkWord{kCmdAudio});
        if (!rd) {
            wire_faults_.add();
            return;
        }
        read_point = PcmRingPoint::of(*rd);
        const auto w = link.transfer(s.write_point.wire_word());
        if (!w) {
            wire_faults_.add();
            return;
        }
    }
    exchanges_.add();

    fd.observe_read_point(read_point);
}

void CommandSeat::answer_no_play_(hal::ISpiTransport& link) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    current_track_.reset();
    send_ack_(link, std::nullopt, false);
}

void CommandSeat::hold_play_(hal::ISpiTransport& link) noexcept {
    TASTY_SEAT_BODY(CommandSeat);

    if (!sheet_.waited_past())
        return;
    paused_ = false;
    play_refusals_.add();
    answer_no_play_(link);
}

void CommandSeat::arm_play_(
    hal::ISpiTransport& link,
    IPcmFeed& fd,
    svc::TrackNumber track,
    bool loop
) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    paused_ = false;

    if (!fd.can_serve()) {
        play_.arm(mint_(), PlayAct{.track = track, .loop = loop});
        play_.declined();
        play_refusals_.add();
        answer_no_play_(link);
        return;
    }

    const PlayAct ask{.track = track, .loop = loop, .served_before = fd.state().served};
    play_.arm(mint_(), ask);
    if (auto r = fd.play(track, loop); !r) {
        play_.declined();
        play_refusals_.add();
        answer_no_play_(link);
    }
}

void CommandSeat::tick(hal::ISpiTransport& link, IPcmFeed& fd) noexcept {
    TASTY_SEAT_BODY(CommandSeat);
    retry_feed_(fd);

    const std::optional<Status> st = read_status_(link);
    if (!st)
        return;

    if (play_.owed()) {
        const PcmFeedState s = fd.state();
        if (!s.primed || s.served == play_.act().served_before) {
            if (!play_.waited_past())
                return;
            ack_timeouts_.add();
            play_.stranded();
            answer_no_play_(link);
            return;
        }
        current_track_ = s.playing ? std::optional<svc::TrackNumber>{play_.act().track}
                                   : std::nullopt;
        play_.answered();
        send_ack_(link, current_track_, s.playing);
        pump_(link, fd);
        return;
    }
    if (st->flags.none()) {
        pump_(link, fd);
        return;
    }

    if (st->flags.has(md::CmdFlags::Play)) {
        if (!st->track) {

            send_ack_(link, current_track_, fd.state().playing);
            return;
        }

        if (sheet_.owed()) {
            hold_play_(link);
            return;
        }
        arm_play_(link, fd, *st->track, st->flags.has(md::CmdFlags::Loop));
        return;
    }
    if (st->flags.has(md::CmdFlags::Stop)) {

        if (st->fade == 0) {
            paused_ = true;
            if (auto r = fd.stop(); !r)
                paused_ = false;
        }
    } else if (st->flags.has(md::CmdFlags::Resume)) {
        paused_ = false;
        (void)fd.resume();
    }
    send_ack_(link, current_track_, fd.state().playing);
    pump_(link, fd);
}

}
