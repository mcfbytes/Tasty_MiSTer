// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mt32_usb_desk.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <span>
#include <string>

#include "app/browse_source.h"
#include "app/recents/ui_write_lane.h"
#include "app/uart_modes.h"
#include "svc/card_dirs.h"

namespace mister::app {

namespace {

using namespace std::chrono_literals;

constexpr std::string_view kProfilePrefix = "mt32pimode.";
constexpr std::size_t kProfileBytes = 2;
constexpr auto kRetryFor = 5s;
constexpr auto kFirstTry = 125ms;
constexpr auto kRetryEvery = 100ms;

}

bool Mt32UsbDesk::usb_midi() const noexcept {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    if (!view_.capable())
        return false;
    const UartPersist live = view_.binding.live();
    return live.mode == UartMode::Midi && live.midilink == MidiLinkMode::UsbMidi;
}

void Mt32UsbDesk::serve() noexcept {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    follow_();
    retry_once_();
}

void Mt32UsbDesk::follow_() {
    UartView next{};
    if (!reader_.take_if_changed(w_.uart, next))
        return;
    view_ = next;
    if (scope_ == view_.scope)
        return;
    scope_ = view_.scope;
    enabled_ = false;
    synth_ = Mt32Synth::NotSet;
    rom_ = Mt32Rom::Mt32Old;
    font_ = {};
    reversed_ = false;
    retry_.reset();
    if (usb_midi())
        load_();
}

std::string Mt32UsbDesk::profile_rel_() const {
    std::string name{kProfilePrefix};
    name += view_.core.view();
    return svc::card_rel({svc::kConfigDir, name});
}

void Mt32UsbDesk::load_() {
    const std::optional<std::string> held = w_.storage.read_text(
        profile_rel_(),
        proto::FileSize{kProfileBytes + 1}
    );
    if (!held || held->empty() || held->size() > kProfileBytes)
        return;
    synth_ = mt32_synth_of(std::as_bytes(std::span{*held}).front());
    enabled_ = held->size() == kProfileBytes && (*held)[1] == '\x01';
    if (!enabled_ || synth_ == Mt32Synth::NotSet)
        return;
    const os::RawMonotonicClock::time_point now = w_.clock.now();
    retry_ = Retry{.deadline = now + kRetryFor, .next = now + kFirstTry};
}

void Mt32UsbDesk::retry_once_() {
    if (!retry_)
        return;
    const os::RawMonotonicClock::time_point now = w_.clock.now();
    if (!usb_midi() || now >= retry_->deadline) {
        retry_.reset();
        return;
    }
    if (now < retry_->next)
        return;
    retry_->next = now + kRetryEvery;
    if (send_synth_(synth_))
        retry_.reset();
}

bool Mt32UsbDesk::send_synth_(Mt32Synth synth) {
    if (!sends_() || synth == Mt32Synth::NotSet || !w_.link.listening())
        return false;
    return w_.link.sysex(Mt32SysEx::select(synth));
}

void Mt32UsbDesk::send_(const Mt32SysEx& message) {
    if (!w_.link.sysex(message))
        refusals_.add();
}

void Mt32UsbDesk::toggle_enabled() {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    enabled_ = !enabled_;
    if (!enabled_)
        retry_.reset();
}

void Mt32UsbDesk::step_synth(Mt32Step dir) {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    if (!sends_())
        return;
    retry_.reset();
    const Mt32Synth next = mt32_stepped(kMt32Synths, synth_, dir);
    if (send_synth_(next))
        synth_ = next;
}

void Mt32UsbDesk::step_rom(Mt32Step dir) {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    if (!sends_() || synth_ != Mt32Synth::Munt)
        return;
    rom_ = mt32_stepped(kMt32Roms, rom_, dir);
    send_(Mt32SysEx::select(rom_));
}

void Mt32UsbDesk::step_soundfont(Mt32Step dir) {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    if (!sends_() || synth_ != Mt32Synth::FluidSynth)
        return;
    font_ = font_.stepped(dir);
    send_(Mt32SysEx::select(font_));
}

void Mt32UsbDesk::toggle_stereo() {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    if (!sends_())
        return;
    reversed_ = !reversed_;
    send_(Mt32SysEx::reversed_stereo(reversed_));
}

void Mt32UsbDesk::reboot() {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    if (sends_())
        send_(Mt32SysEx::reboot());
}

bool Mt32UsbDesk::save() {
    TASTY_SEAT_BODY(Mt32UsbDesk);
    if (!usb_midi())
        return true;
    const std::array<std::uint8_t, kProfileBytes> bytes{
        static_cast<std::uint8_t>(synth_),
        static_cast<std::uint8_t>(enabled_)
    };
    if (!w_.writes.arm(profile_rel_(), std::as_bytes(std::span<const std::uint8_t>{bytes}))) {
        refusals_.add();
        return false;
    }
    return true;
}

}
