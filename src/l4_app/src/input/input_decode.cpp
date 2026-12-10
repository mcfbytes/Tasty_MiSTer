// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/seat.h"
#include "app/input/input_decode.h"

#include "app/input/joy_menu_chords_impl.h"
#include "app/input/key_router_impl.h"

#include "app/input/lw_pad_endpoint.h"

#include <linux/input.h>
#include <sys/epoll.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <optional>
#include <utility>

#include "app/input/host_led_watch.h"
#include "app/link_event_dispatch.h"
#include "app/link_tx_channel.h"
#include "infra/xthread/diag_log.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "os/connect/bt_addr.h"

namespace mister::app::input {

namespace {

constexpr svc::EvdevCode kKeyF12{88};

constexpr svc::DeviceSlot device_slot_of(std::size_t i) noexcept {
    return svc::DeviceSlot{static_cast<std::uint8_t>(i)};
}

constexpr std::chrono::seconds kBtIdleCheck{6};

bool owns_identity(const svc::input::InputDevice& d, svc::DeviceSlot self) noexcept {
    return device_slot_of(d.facts().bind) == self;
}

bool frame_holds(const CaptureFrame& f, svc::EvdevCode code) noexcept {
    for (const svc::EvdevCode held : f.held) {
        if (held.is_unset())
            return false;
        if (held == code)
            return true;
    }
    return false;
}

void frame_hold(CaptureFrame& f, svc::EvdevCode code) noexcept {
    for (svc::EvdevCode& held : f.held) {
        if (!held.is_unset())
            continue;
        held = code;
        return;
    }
}

void frame_release(CaptureFrame& f, svc::EvdevCode code) noexcept {
    const auto end = std::find_if(f.held.begin(), f.held.end(), [](svc::EvdevCode c) noexcept {
        return c.is_unset();
    });
    const auto at = std::find(f.held.begin(), end, code);
    if (at == end)
        return;
    std::move(at + 1, end, at);
    *(end - 1) = svc::EvdevCode{};
}

AxisLevel edge_level(
    const CaptureFrame& f,
    svc::EvdevCode axis,
    const svc::input::AxisCal& cal
) noexcept {
    if (frame_holds(f, axis.key_emu_min()))
        return AxisLevel::of(cal.min, cal);
    if (frame_holds(f, axis.key_emu_max()))
        return AxisLevel::of(cal.max, cal);
    return AxisLevel{};
}

void list_axes(CaptureFrame& f, const svc::input::InputDevice& d) noexcept {
    constexpr std::uint16_t kAxisCodes{svc::input::kAxisCount};
    auto room = std::ranges::find_if(f.axes, [](const auto& a) { return !a.has_value(); });
    for (std::uint16_t c = 0; c < kAxisCodes && room != f.axes.end(); ++c) {
        const svc::EvdevCode code{c};
        const svc::input::AxisCal& cal = d.axis(code);
        if (!cal.spans())
            continue;
        *room++ = FrameAxis{code, edge_level(f, code, cal)};
    }
}

bool has_abs_axis(const svc::input::InputDevice& d) noexcept {
    constexpr std::uint16_t kAxisCodes{svc::input::kAxisCount};
    for (std::uint16_t c = 0; c < kAxisCodes; ++c) {
        const svc::input::AxisCal& cal = d.axis(svc::EvdevCode{c});
        if (cal.spans())
            return true;
    }
    return false;
}

DeviceKind kind_of(const svc::input::InputDevice& d) noexcept {
    switch (d.quirk()) {
        case svc::input::QuirkId::Mssp:
        case svc::input::QuirkId::Paddle:
        case svc::input::QuirkId::Spinner:
            return DeviceKind::Spinner;
        case svc::input::QuirkId::LightGun:
        case svc::input::QuirkId::OpenFire:
        case svc::input::QuirkId::Wiimote:
        case svc::input::QuirkId::TouchGun:
        case svc::input::QuirkId::LightGunCrt:
        case svc::input::QuirkId::LightGunMouse:
            return DeviceKind::LightGun;
        case svc::input::QuirkId::Wheel:
            return DeviceKind::Wheel;
        case svc::input::QuirkId::AtariVcs:
        case svc::input::QuirkId::Ds3:
        case svc::input::QuirkId::Ds4:
        case svc::input::QuirkId::Ds4Touch:
            return DeviceKind::Gamepad;
        case svc::input::QuirkId::Jamma:
        case svc::input::QuirkId::Jamma2:
            return DeviceKind::FightStick;
        case svc::input::QuirkId::Shift:
            return DeviceKind::Gamepad;
        case svc::input::QuirkId::None:
        case svc::input::QuirkId::Count:
            break;
    }
    if (d.is_mouse())
        return DeviceKind::Mouse;
    if (!has_abs_axis(d))
        return DeviceKind::Keyboard;
    if (infra::icontains(d.identity().name, "arcade"))
        return DeviceKind::FightStick;
    return DeviceKind::Gamepad;
}

DeviceBus bus_of(const svc::input::DeviceFacts& f) noexcept {
    if (f.id.bustype == BUS_BLUETOOTH || svc::input::bt_idle_eligible(f)) {
        return DeviceBus::Bluetooth;
    }
    if (f.id.bustype == BUS_USB)
        return DeviceBus::Usb;
    return DeviceBus::Other;
}

void fill_entry(
    RosterEntry& e,
    const svc::input::InputDevice& d,
    svc::DeviceSlot slot,
    const svc::input::PlayerSlots& players,
    const svc::input::KeyList& unique
) noexcept {
    const svc::input::DeviceIdentity& id = d.identity();
    e.key = svc::input::PlayerSlots::hash_of(id);
    e.slot = slot;
    e.kind = kind_of(d);
    e.bus = bus_of(d.facts());
    e.map = d.map_origin();
    e.rumble = d.has_rumble();
    e.vid = id.vid;
    e.pid = id.pid;
    e.player = players.slot_of(id);
    if (svc::input::bt_idle_eligible(d.facts())) {
        const Ex<os::connect::BtAddr> addr = os::connect::BtAddr::parse(d.mac());
        if (addr)
            e.addr = *addr;
    }
    (void)e.name.assign(id.name);
    (void)e.id.assign(id.merge_id);
    (void)e.sysfs.assign(d.sysfs());
    (void)e.unique.assign(svc::input::forced_unique_name(id, unique).view());
}

}

Ex<InputDecode::Fds> InputDecode::Fds::create(
    xthread::WakeFlag& ctrl,
    infra::OptRef<HostLedWatch> led
) noexcept {
    if (ctrl.fd() < 0) {
        if (auto c = ctrl.open_fd(); !c)
            return std::unexpected(c.error());
    }
    auto epoll = os::EpollSet::create();
    if (!epoll)
        return std::unexpected(epoll.error());
    if (auto added = epoll->add(ctrl.fd()); !added)
        return std::unexpected(added.error());
    if (led) {

        epoll_event led_ev{};
        led_ev.events = EPOLLPRI;
        led_ev.data.fd = HostLedWatch::fd_of(*led).get();
        if (::epoll_ctl(epoll->fd(), EPOLL_CTL_ADD, led_ev.data.fd, &led_ev) != 0) {
            return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
        }
    }
    return Fds{std::move(*epoll), led};
}

InputDecode::InputDecode(
    Fds fds,
    svc::input::InputService& svc,
    DeviceTableLoans& tables,
    os::IClock& clock,
    Wiring w
) noexcept
    : ctrl_(w.ctrl),
      gates_cell_(w.gates),
      key_focus_(w.key_focus),
      hotplug_(w.hotplug),
      joy_edge_reset_(w.joy_edge_reset),
      activity_(w.activity),
      capture_arm_(w.capture_arm),
      capture_hit_(w.capture_hit),
      rumble_players_(w.rumble_players),
      svc_(svc),
      tables_rx_(tables.worker()),
      diag_(w.diag),
      inbox_(w.inbox),
      rt_kick_(w.rt_kick),
      rumble_(svc, w.rumble_players, w.diag),
      rumble_levels_(w.rumble_levels),
      clock_(clock),
      core_facts_(w.core_facts),
      launcher_cell_(w.cell),
      launcher_keys_(w.cell ? w.keys : infra::OptRef<LauncherKeyBridge>{}),
      chords_(launcher_keys_),
      key_router_(
          KeyRouter::Wiring{
              .svc = svc,
              .kbd = kbd_,
              .clock = clock,
              .tally = tally_,
              .launcher_keys = launcher_keys_
          }
      ),
      menu_keys_(w.menu_keys),
      led_(fds.led_),
      mouse_divider_(clock),
      pads_(w.pads),
      pad_egress_(w.inbox, w.pads),
      autofire_(clock, w.core_frames),
      spinner_(pad_egress_),
      notice_cell_(w.notice),
      joy_(w.joy_edge_reset, w.activity, svc, pad_egress_, autofire_, tally_),
      sticks_(w.joy_edge_reset, w.activity, svc, pad_egress_),
      egress_(kbd_, mouse_, w.inbox, w.activity, w.diag, w.pads),
      epoll_(std::move(fds.epoll_), w.hotplug),
      rules_cell_(w.rules),
      players_reset_(w.players_reset),
      roster_cell_(w.roster),
      frame_cell_(w.capture_frame),
      bt_idle_(w.bt_idle) {

    for (const cores::InputSinkId id : cores::kInputSinkIds)
        sinks_[infra::ordinal(id)] = cores::make_input_sink(id);
    {

        const SeatScope stands_in_for_input{kSeat};
        gates_ = svc::InputGates{svc_.grabbed(), false, false};
        published_gates_ = gates_;
        gates_cell_.publish(gates_);
        (void)take_tables_();
    }
    rebuild_registrations(Reseat::Skip);
    {

        const SeatScope stands_in_for_input{kSeat};
        refresh_roster_();
    }
}

Ex<void> InputDecode::watch(const xthread::ParkFds& fds) noexcept {
    return epoll_.watch(fds);
}

namespace {

std::uint32_t device_key(const svc::input::InputDevice& d) noexcept {
    constexpr std::uint32_t kFnvOffsetBasis = 2166136261u;
    constexpr std::uint32_t kFnvPrime = 16777619u;
    const svc::input::DeviceIdentity& id = d.identity();
    std::uint32_t h = kFnvOffsetBasis;
    auto mix = [&h](std::uint8_t b) noexcept {
        h ^= b;
        h *= kFnvPrime;
    };
    const std::string& s = !id.merge_id.empty() ? id.merge_id : id.id;
    for (const char c : s)
        mix(static_cast<std::uint8_t>(c));
    for (const std::uint8_t b : id.vid.bytes_le())
        mix(b);
    for (const std::uint8_t b : id.pid.bytes_le())
        mix(b);
    return h != 0u ? h : 1u;
}
}

void InputDecode::rebuild_registrations(Reseat bridge) {

    epoll_.restart_registrations();
    for (svc::input::InputDevice& d : svc_.devices()) {
        (void)epoll_.readd(d.fd());
    }
    const int watch = svc_.hotplug().fd();
    (void)epoll_.readd(watch);

    const os::RawMonotonicClock::time_point at = clock_.now();
    std::size_t slot = 0;
    for (svc::input::InputDevice& d : svc_.devices()) {
        if (slot >= svc::input::DeviceTable::kMaxDevices)
            break;
        const svc::DeviceSlot dev = device_slot_of(slot);
        DeviceInputState& state = devices_[dev];
        const std::uint32_t key = device_key(d);
        if (state.key != key) {
            state.key = key;
            state.prev_menu = d.report().menu_buttons;
            if (bridge == Reseat::Bridge && launcher_keys_)
                launcher_keys_->reseat_pad(dev, state.prev_menu);
            state.ui_down = KeyDownSet{};

            bt_clocks_[dev] = BtIdleClock{.last_key = at};
        }
        ++slot;
    }

    for (; slot < svc::input::DeviceTable::kMaxDevices; ++slot) {
        const svc::DeviceSlot dev = device_slot_of(slot);
        DeviceInputState& state = devices_[dev];
        state.key = 0;
        state.prev_menu = {};
        if (bridge == Reseat::Bridge && launcher_keys_)
            launcher_keys_->reseat_pad(dev, {});
        state.ui_down = KeyDownSet{};
        bt_clocks_[dev] = BtIdleClock{};
    }
    seen_gen_ = svc_.devices_generation();
    roster_owed_ = true;
}

unsigned InputDecode::take_tables_() noexcept {
    unsigned n = 0;
    while (auto job = tables_rx_.take()) {
        deregister_devices_();
        svc_.install(*job);
        job.complete();
        ++n;
    }
    return n;
}

void InputDecode::deregister_devices_() noexcept {
    for (const svc::input::InputDevice& d : svc_.devices()) {
        epoll_.remove(d.fd());
    }
}

bool InputDecode::apply_requests() {
    bool rebuilt = false;

    if (const auto focus = focus_reader_.take_if_changed(key_focus_)) {
        focus_ = *focus;
        gates_.osd_visible = raises_osd_gate(focus_);
    }

    gates_.grabbed = svc_.grabbed();
    publish_gates_();

    if (!muted_ && core_facts_reader_.take_if_changed(core_facts_, core_facts_scratch_))
        bind_core_facts_();
    take_rules_();
    take_players_reset_();

    if (take_tables_() != 0u) {
        rebuild_registrations(Reseat::Bridge);
        rebuilt = true;
    }

    if (svc_.devices_generation() != seen_gen_) {
        rebuild_registrations(Reseat::Bridge);
        rebuilt = true;
    }
    refresh_roster_();
    return rebuilt;
}

void InputDecode::publish_gates_() noexcept {
    if (gates_ == published_gates_)
        return;
    gates_cell_.publish(gates_);
    published_gates_ = gates_;
}

void InputDecode::begin_round() {
    tally_.round();
}

void InputDecode::prepare_wait() {
    rebuilt_ = apply_requests();
    rumble_.refresh();
    take_rumble_levels_();

    serve_sink_();
    kick_for_landed_();
}

infra::ParkTimeout InputDecode::wait_bound(infra::ParkTimeout timeout) const noexcept {

    const infra::ParkTimeout base = pads_ && pads_->events_pending()
        ? infra::sooner_of(timeout, LwPadEndpoint::kEventRetry)
        : timeout;
    const os::RawMonotonicClock::time_point now = clock_.now();
    const infra::ParkTimeout engines = infra::sooner_of(
        base,
        infra::sooner_of(autofire_.bound(), mouse_emu_.bound(now))
    );
    if (!sink_)
        return engines;
    const auto due = sink_->deadline();
    return due ? infra::park_timeout_for(*due - now, engines) : engines;
}

void InputDecode::wait_events(infra::ParkTimeout timeout) noexcept {
    ready_ = epoll_.wait(wait_bound(timeout));
}

void InputDecode::bind_core_facts_() noexcept {
    const cores::HostPolicy& policy = core_facts_scratch_.policy();
    key_router_.bind(policy);
    const auto& made = sinks_[infra::ordinal(policy.input_sink)];
    sink_ = made ? infra::OptRef<cores::IInputSink>{*made} : infra::OptRef<cores::IInputSink>{};
    key_router_.set_sink(sink_);
    if (sink_)
        sink_->bind(clock_.now());
}

void InputDecode::serve_sink_() noexcept {
    if (!sink_)
        return;
    sink_->tick(clock_.now());
    (void)egress_.flush_sink_frames(*sink_);
}

void InputDecode::kick_for_landed_() noexcept {
    const infra::Tally at = inbox_.pushes();
    if (at == kicked_at_)
        return;
    kicked_at_ = at;
    if (rt_kick_.kick_once())
        tally_.kick();
}

bool InputDecode::begin_batch() {
    if (!ready_) {
        ready_ = Ex<os::EpollSet::Ready>{os::EpollSet::Ready{}};
        rebuilt_ = false;
        counts_cell_.publish(counts());
        return false;
    }

    if (const auto a = arm_reader_.take_if_changed(capture_arm_))
        arm_ = *a;
    arm_stream_();
    bridging_ = false;
    if (launcher_keys_) {
        const bool wants = (launcher_cell_->sample().value.owns_screen || bridges_keys(focus_))
            && !muted_
            && !gates_.osd_visible;
        bridging_ = launcher_keys_->set_active(wants);
    }
    return true;
}

void InputDecode::park() noexcept {
    if (pads_)
        pads_->on_pause();

    sink_ = std::nullopt;
    key_router_.clear_sink();
    muted_ = true;
    end_ps2_control();
}

void InputDecode::unpark() noexcept {
    if (pads_)
        pads_->on_resume();
    muted_ = false;
}

bool InputDecode::parked() const noexcept {
    return muted_ && !(pads_ && pads_->bound());
}

void InputDecode::stop_pads() noexcept {
    if (pads_)
        pads_->on_stop();
}

unsigned InputDecode::decode_batch() {
    auto ready = std::exchange(ready_, Ex<os::EpollSet::Ready>{os::EpollSet::Ready{}});
    const bool rebuilt = rebuilt_;
    rebuilt_ = false;

    unsigned decoded = 0;
    bool published = false;
    for (const auto e : ready->events()) {
        const ReadyFd fd_ready = drain_ready_fd(e);
        decoded += fd_ready.decoded;
        published = published || fd_ready.published;
    }
    publish_frame_();
    serve_bt_idle_();
    refresh_roster_();
    serve_engines_();

    if (pads_)
        pads_->serve();

    sticks_.publish(muted_, gates_);
    spinner_.publish(muted_, gates_);

    const bool owed = std::exchange(level_owed_, false);
    if (published || rebuilt || owed || joy_.owes_publish(gates_) || autofire_.owes_publish()) {
        joy_.publish(muted_, gates_);
        tally_.events(decoded);
    }

    if (pads_)
        pads_->serve();

    flush_mouse_();
    const Ps2Egress::Flushed first = egress_.flush_ps2_frames_(muted_, gates_, keys_);
    gates_ = first.gates;
    publish_gates_();
    gates_ = egress_.sweep_dropped_keys_(gates_, keys_);
    publish_gates_();
    egress_.note_dropped_mouse_();
    const Ps2Egress::Flushed second = egress_.flush_ps2_frames_(muted_, gates_, keys_);
    gates_ = second.gates;
    publish_gates_();
    serve_sink_();

    if (!muted_)
        kick_for_landed_();
    counts_cell_.publish(counts());
    return decoded;
}

InputDecode::ReadyFd InputDecode::drain_ready_fd(os::EpollSet::Event e) {
    ReadyFd out{};
    const int fd = e.fd();
    if (fd == ctrl_.fd()) {
        ctrl_.drain();
        return out;
    }

    if (fd == epoll_.stop_fd())
        return out;
    if (const auto pause = epoll_.pause_wake(); pause && fd == pause->fd()) {
        pause->drain();
        return out;
    }

    if (led_ && fd == led_->fd().get()) {
        led_->on_ready();
        return out;
    }

    if (e.failed()) {
        if (epoll_.evict(fd))
            tally_.eviction();
        return out;
    }
    auto got = svc_.on_fd_ready(fd);
    if (!got) {

        if (epoll_.evict(fd))
            tally_.eviction();
        return out;
    }
    out.decoded = *got;
    if (fd == svc_.hotplug().fd()) {

        if (svc_.hotplug().take_pending()) {
            epoll_.note_hotplug_consumed();
            hotplug_.request();
        }
        return out;
    }
    std::size_t pos = 0;
    for (svc::input::InputDevice& d : svc_.devices()) {
        if (d.fd() != fd) {
            ++pos;
            continue;
        }
        const svc::DeviceSlot slot = device_slot_of(
            pos < svc::input::DeviceTable::kMaxDevices ? pos : 0u
        );
        note_key_activity_(d);
        if (streamed_(d)) {

            note_frame_(d);
            devices_[slot].prev_menu = d.report().menu_buttons;
            break;
        }
        maybe_capture(d, slot);
        publish_from(d.report(), d.is_mouse(), slot, route_engines_(d));
        out.published = true;
        break;
    }
    return out;
}

void InputDecode::on(const proto::LinkEvent::Ps2Control& c) {
    kbd_.accept_control(c.keyboard);
    mouse_.accept_control(c.mouse);
}

void InputDecode::take_rumble_levels_() noexcept {
    if (!rumble_levels_)
        return;
    if (!rumble_levels_reader_.take_if_changed(*rumble_levels_, rumble_levels_scratch_))
        return;
    for (const svc::PlayerIndex p : svc::kPlayers) {
        const hal::LinkWord level = rumble_levels_scratch_.levels[p];
        if (level != rumble_.last_applied(p))
            rumble_.on_level(p, level);
    }
}

void InputDecode::on(const proto::LinkEvent::Ps2ControlEnded&) noexcept {
    end_ps2_control();
}

void InputDecode::on(const proto::LinkEvent::PolledWord& w) noexcept {
    switch (w.shape) {
        case proto::user_io::PollShape::RumblePoll:
            rumble_.on(w);
            return;
        case proto::user_io::PollShape::F12ModPoll:
            key_router_.note_f12_word(w.word);
            return;
        case proto::user_io::PollShape::KbdController:

            if (sink_)
                sink_->controller_word(w.word, clock_.now());
            return;
        case proto::user_io::PollShape::ChangeCounter:
        case proto::user_io::PollShape::InfoPoll:
        case proto::user_io::PollShape::kCount:
            break;
    }
    ++link_event_misrouted_;
}

void InputDecode::end_ps2_control() noexcept {
    kbd_.end_control();
    mouse_.end_control();
}

void InputDecode::misrouted(const proto::LinkEvent&) noexcept {
    TASTY_SEAT_BODY(InputDecode);
    ++link_event_misrouted_;
}

static_assert(LinkEventInputSink<InputDecode>);

void InputDecode::flush_mouse_() {
    const auto p = mouse_divider_.flush();
    if (!p)
        return;

    if (!gates_.osd_visible && sink_) {
        sink_->mouse(p->motion, p->buttons, clock_.now());
        tally_.mouse_packet();
        activity_.add();
        return;
    }
    if (!gates_.osd_visible) {
        if (mouse_.motion(p->motion, p->buttons)) {
            tally_.mouse_packet();
            activity_.add();
        }
    }
}

bool InputDecode::push_ui_edge(const RawKeyEdge& e) {
    if (muted_)
        return true;
    if (menu_keys_.push(e)) {

        keys_.menu_keys.add();
        return true;
    }
    keys_.menu_keys_dropped.add();
    diag_.appendf(
        "{\"t\":\"input_drop\",\"ring\":\"ui_keys\",\"cap\":%u,"
        "\"dropped\":%s,\"code\":%s,\"pressed\":%u}",
        static_cast<unsigned>(kMenuKeySlots),
        keys_.menu_keys_dropped.text().c_str(),
        e.code.decimal_text().c_str(),
        static_cast<unsigned>(e.pressed)
    );
    return false;
}

bool InputDecode::push_joy_menu_edge(const RawKeyEdge& e) {
    if (!push_ui_edge(e))
        return false;
    ++joy_ui_keys_;
    return true;
}

void InputDecode::publish_from(
    const svc::input::DeviceReport& r,
    bool is_mouse,
    svc::DeviceSlot slot,
    EngineRoute route
) {

    const KeyFocus focus = focus_;

    const bool one_hit = arm_.armed && arm_.mode == CaptureMode::OneHit;
    DeviceInputState& state = devices_[slot];
    if (route.keys_to_router)
        key_router_.route(r, slot, focus, bridging_, devices_, *this);

    if (!one_hit && route.osd_combo) {
        for (std::uint8_t i = 0; i < r.osd_makes; ++i) {
            if (!push_joy_menu_edge(RawKeyEdge{kKeyF12, true, KeyIntent::Key}))
                break;
        }
        for (std::uint8_t i = 0; i < r.osd_breaks; ++i) {
            if (!push_joy_menu_edge(RawKeyEdge{kKeyF12, false, KeyIntent::Key}))
                break;
        }
    }

    if (!is_mouse) {
        chords_.publish_joy_menu(r, slot, focus, one_hit || bridging_, state.prev_menu, *this);
    }

    if (is_mouse) {

        if (svc_.grabbed()) {
            mouse_divider_.accumulate(r.motion);
        }

        mouse_divider_.note_buttons(svc_.mouse_button_level());
    }
}

void InputDecode::maybe_capture(const svc::input::InputDevice& d, svc::DeviceSlot slot) {
    if (!arm_.armed || arm_.mode == CaptureMode::Stream)
        return;
    if (arm_.token == CaptureToken{} || arm_.token == capture_served_)
        return;

    const bool want_key = arm_.mode == CaptureMode::OneKey;
    const svc::input::DeviceReport& r = d.report();
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!e.pressed || e.code.is_key() != want_key)
            continue;
        const svc::input::DeviceIdentity& id = d.identity();
        CaptureHit hit{};
        hit.token = arm_.token;
        hit.unique_hash = id.unique_hash;
        hit.key = svc::input::PlayerSlots::hash_of(id);

        hit.code = want_key ? d.engines().keys.source_of(e.code) : e.code;
        hit.device_ordinal = slot;
        hit.mod = d.mod();
        hit.unique_filenames = id.unique_filenames;
        hit.vid = id.vid;
        hit.pid = id.pid;
        (void)hit.id.assign(id.id);
        hit.id_clipped = hit.id.clipped();
        capture_hit_.publish(hit);
        capture_served_ = arm_.token;
        tally_.capture();
        return;
    }
}

InputDecode::EngineRoute InputDecode::route_engines_(svc::input::InputDevice& d) noexcept {
    EngineRoute route{};
    const std::optional<svc::PlayerIndex> player = svc_.players().slot_of(d.identity());
    if (autofire_.on_report(d, player, gates_))
        route.osd_combo = false;
    spinner_.on_report(d, player);
    if (kbd_emu_.on_report(d) && svc_.set_kbd_emu(kbd_emu_.mode()))
        level_owed_ = true;
    if (kbd_emu_.takes_keys(d))
        route.keys_to_router = false;
    if (mouse_emu_.on_report(d, kbd_emu_.mode(), gates_.osd_visible))
        route.keys_to_router = false;
    if (const std::optional<RawKeyEdge> reset = reset_watch_.on_report(d))
        (void)push_ui_edge(*reset);
    if (std::optional<svc::input::InputNotice> n = d.engines().gun.take_notice())
        device_notice_ = n;
    return route;
}

void InputDecode::serve_engines_() noexcept {
    autofire_.tick();

    if (const std::optional<svc::MouseMotion> step = mouse_emu_.tick(clock_.now());
        step && svc_.grabbed())
        mouse_divider_.accumulate_emulated(*step);
    mouse_divider_.note_emulated_buttons(mouse_emu_.buttons());
    if (!notice_cell_)
        return;
    std::optional<svc::input::InputNotice> notice = std::exchange(device_notice_, std::nullopt);
    if (!notice)
        notice = autofire_.take_notice();
    if (!notice)
        notice = kbd_emu_.take_notice();
    if (!notice)
        return;
    notice_seq_.add();
    notice_cell_->publish(InputNoticeRecord{.seq = notice_seq_, .notice = *notice});
}

void InputDecode::latch_rules() noexcept {
    const SeatScope stands_in_for_input{kSeat};
    take_rules_();
}

void InputDecode::take_rules_() noexcept {
    if (!rules_cell_ || !rules_reader_.take_if_changed(*rules_cell_, rules_))
        return;
    svc_.apply_deadzone_rules(rules_.deadzone_rules());
    svc_.set_cfg_rumble(rules_.rumble);
    svc_.set_unique_mapping(rules_.unique_mapping);
    svc_.set_player_locks(rules_.locks);
    chords_.set_confirm(rules_.confirm);
    autofire_.set_rules(rules_.autofire);
    mouse_emu_.set_rules(rules_.pointer);
    spinner_.set_rules(rules_.pointer);
    kbd_emu_.set_rules(rules_.roles);
    reset_watch_.set_rules(rules_.keyboard);
    mouse_divider_.set_throttle(rules_.pointer.throttle);
    unique_rows_ = rules_.unique_mapping;
    roster_owed_ = true;
    if (rules_.bt_idle == bt_idle_after_)
        return;
    bt_idle_after_ = rules_.bt_idle;
    restart_bt_idle_();
}

void InputDecode::take_players_reset_() noexcept {
    if (!players_reset_ || !players_reset_seen_.take(*players_reset_))
        return;
    svc_.reset_players();
    autofire_.reset();
    roster_owed_ = true;
    level_owed_ = true;
}

void InputDecode::refresh_roster_() noexcept {
    if (!roster_cell_)
        return;
    const svc::input::InputServiceCounts& census = svc_.counters().record();
    for (const svc::PlayerIndex p : svc::kPlayers) {
        if (census.slot_hash[p] == roster_slots_[p])
            continue;
        roster_slots_[p] = census.slot_hash[p];
        roster_owed_ = true;
    }
    if (!roster_owed_)
        return;
    roster_owed_ = false;
    publish_roster_();
}

void InputDecode::publish_roster_() noexcept {
    for (std::optional<RosterEntry>& e : roster_image_.entries)
        e.reset();
    std::size_t listed = 0;
    std::size_t self = 0;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        if (self >= DeviceRoster::kMaxEntries)
            break;
        const svc::DeviceSlot slot = device_slot_of(self++);
        if (!owns_identity(d, slot))
            continue;
        fill_entry(roster_image_.entries[listed].emplace(), d, slot, svc_.players(), unique_rows_);
        ++listed;
    }
    roster_cell_->publish(roster_image_);
}

void InputDecode::arm_stream_() noexcept {
    streaming_ = frame_cell_
        && arm_.armed
        && arm_.mode == CaptureMode::Stream
        && arm_.token != CaptureToken::kNone
        && arm_.device.is_bound();

    const std::optional<svc::KeyHash> held = streaming_ ? std::optional<svc::KeyHash>{arm_.device}
                                                        : std::nullopt;
    if (svc_.hold_out(held))
        level_owed_ = true;
    if (!streaming_ || frame_.token == arm_.token)
        return;
    frame_ = CaptureFrame{};
    frame_.token = arm_.token;
    frame_.device = arm_.device;
}

bool InputDecode::streamed_(const svc::input::InputDevice& d) const noexcept {
    return streaming_ && svc::input::PlayerSlots::hash_of(d.identity()) == arm_.device;
}

void InputDecode::note_frame_(const svc::input::InputDevice& d) noexcept {
    const svc::input::DeviceReport& r = d.report();
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!e.pressed) {
            frame_release(frame_, e.code);
            continue;
        }
        if (frame_holds(frame_, e.code))
            continue;
        frame_.presses.add();
        frame_.last_press = e.code;
        frame_hold(frame_, e.code);
    }
}

void InputDecode::publish_frame_() noexcept {
    if (!streaming_)
        return;
    for (std::optional<FrameAxis>& a : frame_.axes)
        a.reset();
    frame_.aim.reset();
    bool present = false;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        if (svc::input::PlayerSlots::hash_of(d.identity()) != arm_.device)
            continue;
        present = true;
        list_axes(frame_, d);
        if (d.engines().gun.is_gun())
            frame_.aim = d.engines().gun.aim();
    }
    if (!present)
        frame_.held.fill(svc::EvdevCode{});
    frame_.state = present ? FrameState::Live : FrameState::Lost;
    frame_cell_->publish(frame_);
}

bool InputDecode::bt_idle_live_() const noexcept {
    return bt_idle_ && !bt_idle_after_.never();
}

void InputDecode::note_key_activity_(const svc::input::InputDevice& d) noexcept {
    if (!bt_idle_live_() || d.report().keys.empty())
        return;
    const unsigned owner = d.facts().bind;
    if (owner >= svc::input::DeviceTable::kMaxDevices)
        return;
    bt_clocks_[device_slot_of(owner)].keyed = true;
    bt_keyed_ = true;
}

void InputDecode::restart_bt_idle_() noexcept {
    const os::RawMonotonicClock::time_point now = clock_.now();
    for (BtIdleClock& c : bt_clocks_)
        c = BtIdleClock{.last_key = now};
    bt_keyed_ = false;
    bt_next_check_ = now + kBtIdleCheck;
}

void InputDecode::serve_bt_idle_() noexcept {
    if (!bt_idle_live_())
        return;
    const os::RawMonotonicClock::time_point now = clock_.now();
    if (bt_keyed_) {
        for (BtIdleClock& c : bt_clocks_) {
            if (c.keyed)
                c = BtIdleClock{.last_key = now};
        }
        bt_keyed_ = false;
    }
    if (now < bt_next_check_)
        return;
    bt_next_check_ = now + kBtIdleCheck;
    for (std::optional<os::connect::BtAddr>& a : bt_ask_.addrs)
        a.reset();
    std::size_t asked = 0;
    std::size_t self = 0;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        if (self >= svc::input::DeviceTable::kMaxDevices || asked == BtIdleAsk::kMax)
            break;
        const svc::DeviceSlot at = device_slot_of(self++);
        if (!owns_identity(d, at) || !svc::input::bt_idle_eligible(d.facts()))
            continue;
        BtIdleClock& c = bt_clocks_[at];
        if (now - c.last_key < bt_idle_after_.span())
            continue;
        const Ex<os::connect::BtAddr> addr = os::connect::BtAddr::parse(d.mac());
        if (!addr)
            continue;
        bt_ask_.addrs[asked] = *addr;
        ++asked;

        c.last_key = now;
    }
    if (asked != 0)
        bt_idle_->publish(bt_ask_);
}

InputDecode::Counts InputDecode::counts() const noexcept {
    Counts c{};
    c.rounds = tally_.rounds();
    c.events = tally_.events();
    c.keys_published = tally_.keys_published();
    c.keys_emitted = tally_.keys_emitted();
    c.mouse_packets = tally_.mouse_packets();
    c.kicks = tally_.kicks();
    c.fd_evictions = tally_.evictions();
    c.registered = epoll_.registered();
    c.joy_seen = tally_.joy_seen();
    c.joy_players = tally_.joy_players();
    c.captures = tally_.captures();
    c.keys = keys_;
    c.service = svc_.counters().record();
    return c;
}

}
