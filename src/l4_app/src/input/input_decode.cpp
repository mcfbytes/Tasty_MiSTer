// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/fnv1a_32.h"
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
#include <span>
#include <type_traits>
#include <utility>

#include "app/input/bt_idle_watch.h"
#include "app/input/host_led_watch.h"
#include "app/input/menu_code.h"
#include "app/input/roster_publisher.h"
#include "app/link_event_dispatch.h"
#include "app/link_tx_channel.h"
#include "cores/registry.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"

namespace mister::app::input {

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

static_assert(
    std::is_constructible_v<
        InputDecode,
        InputDecode::Fds,
        svc::input::InputService,
        DeviceTableLoans&,
        const os::IClock&,
        InputDecode::Wiring>,
    "the intended constructor must still exist"
);
static_assert(
    !std::is_default_constructible_v<InputDecode>,
    "an unopened decode lane must have no representation"
);

InputDecode::InputDecode(
    Fds fds,
    svc::input::InputService svc,
    DeviceTableLoans& tables,
    const os::IClock& clock,
    Wiring w
) noexcept
    : ctrl_(w.ctrl),
      gates_cell_(w.gates),
      key_focus_(w.key_focus),
      hotplug_(w.hotplug),
      joy_edge_reset_(w.joy_edge_reset),
      activity_(w.activity),
      rumble_players_(w.rumble_players),
      svc_(std::move(svc)),
      tables_rx_(tables.worker()),
      inbox_(w.inbox),
      rt_kick_(w.rt_kick),
      rumble_(w.rumble_players, w.diag),
      wheel_forces_(w.wheel_players),
      joycon_gesture_(w.joycon_ask, w.hotplug),
      rumble_levels_(w.rumble_levels),
      clock_(clock),
      core_facts_(w.core_facts),
      launcher_(w.launcher),
      key_router_(clock),
      menu_edges_(w.menu_keys, w.diag),
      led_(fds.led_),
      mouse_divider_(clock),
      pads_(w.pads),
      autofire_(clock, w.core_frames),
      dials_(w.joy_edge_reset, w.activity),
      notice_cell_(w.notice),
      joy_(w.joy_edge_reset, w.activity),
      sticks_(w.joy_edge_reset, w.activity),
      egress_(w.activity, w.diag),
      epoll_(std::move(fds.epoll_), w.hotplug),
      rules_cell_(w.rules),
      players_reset_(w.players_reset),
      roster_publisher_(w.roster),
      capture_(w.capture_arm, w.capture_hit, w.capture_frame),
      bt_idle_(clock, w.bt_idle),
      held_keys_cell_(w.held_keys),
      option_cell_(w.options),
      status_cell_(w.status),
      counts_cell_(w.counts) {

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
        roster_publisher_.refresh(svc_);
    }
}

Ex<void> InputDecode::watch(const xthread::SeatParkFds<SeatTag::Input>& fds) noexcept {
    return epoll_.watch(fds);
}

namespace {

std::uint32_t device_key(const svc::input::InputDevice& d) noexcept {
    const svc::input::DeviceIdentity& id = d.identity();
    const std::string& s = !id.merge_id.empty() ? id.merge_id : id.id;
    std::uint32_t h = infra::fnv1a_32(s);
    for (const std::uint8_t b : id.vid.bytes_le())
        h = infra::fnv1a_32_step(h, b);
    for (const std::uint8_t b : id.pid.bytes_le())
        h = infra::fnv1a_32_step(h, b);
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
        const std::optional<svc::DeviceSlot> place = svc::DeviceSlot::at(slot);
        if (!place)
            break;
        const svc::DeviceSlot dev = *place;
        DeviceInputState& state = devices_[dev];
        const std::uint32_t key = device_key(d);
        if (state.key != key) {
            state.key = key;
            state.prev_menu = d.report().menu_buttons;
            if (bridge == Reseat::Bridge && launcher_)
                launcher_->keys.reseat_pad(dev, state.prev_menu);
            state.ui_down = KeyDownSet{};

            bt_idle_.rearm(dev, at);
        }
        ++slot;
    }

    for (std::optional<svc::DeviceSlot> place = svc::DeviceSlot::at(slot); place;
         place = svc::DeviceSlot::at(++slot)) {
        const svc::DeviceSlot dev = *place;
        DeviceInputState& state = devices_[dev];
        state.key = 0;
        state.prev_menu = {};
        if (bridge == Reseat::Bridge && launcher_)
            launcher_->keys.reseat_pad(dev, {});
        state.ui_down = KeyDownSet{};
        bt_idle_.clear(dev);
    }
    seen_gen_ = svc_.devices_generation();
    roster_publisher_.owe();
}

unsigned InputDecode::take_tables_() noexcept {
    unsigned n = 0;
    while (auto job = tables_rx_.take()) {
        deregister_devices_();
        svc_.install(*job);
        if (!shown_lights_.is_empty())
            svc_.show_lights(shown_lights_);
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
        svc_.note_osd(gates_.osd_visible);
    }

    gates_.grabbed = svc_.grabbed();
    publish_gates_();

    if (!muted_ && core_facts_reader_.take_if_changed(core_facts_, core_facts_scratch_))
        bind_core_facts_();
    take_options_();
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
    roster_publisher_.refresh(svc_);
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
    rumble_.refresh(svc_);
    wheel_forces_.refresh(rules_.roles.wheel_force, svc_);
    take_rumble_levels_();

    serve_sink_();
    serve_lights_();
    kick_for_landed_();
}

infra::ParkTimeout InputDecode::wait_bound(infra::ParkTimeout timeout) const noexcept {

    infra::ParkTimeout base = timeout;
    if (pads_ && pads_->events_pending())
        base = infra::sooner_of(base, LwPadEndpoint::kEventRetry);
    if (dials_.spin_owed())
        base = infra::sooner_of(base, DialEmitter::kSpinRetry);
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
    stop_motors();
    key_router_.bind(policy);
    if (core_facts_scratch_.loaded) {
        menu_claim_.on_core(policy.front_end);
        kbd_emu_.on_core(core_facts_scratch_.keyboard_first);
        apply_kbd_emu_();
        if (core_facts_scratch_.keyboard_first)
            show_mode_on_board_();
    }
    const auto& made = sinks_[infra::ordinal(policy.input_sink)];
    sink_ = made ? infra::OptRef<cores::IInputSink>{*made} : infra::OptRef<cores::IInputSink>{};
    if (sink_)
        sink_->bind(clock_.now());
}

void InputDecode::expect_maps_() noexcept {
    if (!maps_reader_.take_if_changed(core_facts_, maps_scratch_))
        return;
    svc_.expect_maps(maps_scratch_.map_basis());
    stick_routing_ = maps_scratch_.loaded ? maps_scratch_.policy().stick_routing
                                          : infra::OptRef<const svc::input::IStickRouting>{};
}

void InputDecode::take_options_() noexcept {
    if (!option_cell_ || !option_reader_.take_if_changed(*option_cell_, option_scratch_))
        return;
    if (!sink_)
        return;
    for (const OptionTable::Row& r : std::span(option_scratch_.rows).first(option_scratch_.count))
        if (r.decl)
            sink_->option(r.decl->id, proto::FieldValue{r.current});
}

void InputDecode::publish_held_keys_() noexcept {
    if (!held_keys_cell_)
        return;
    const svc::input::HeldKeys now = svc_.held_key_level();
    if (now == published_held_)
        return;
    held_keys_cell_->publish(now);
    published_held_ = now;
}

void InputDecode::serve_sink_() noexcept {
    if (!sink_)
        return;
    sink_->tick(clock_.now());
    (void)egress_.flush_sink_frames(*sink_, {.inbox = inbox_, .lw = pads_});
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

    if (capture_.begin_batch(svc_))
        level_owed_ = true;
    bridging_ = false;
    if (launcher_) {
        const bool wants = (launcher_->cell.sample().value.owns_screen || bridges_keys(focus_))
            && !muted_
            && !gates_.osd_visible;
        bridging_ = launcher_->keys.set_active(wants);
    }
    return true;
}

void InputDecode::park() noexcept {
    if (pads_)
        pads_->on_pause();

    sink_ = std::nullopt;
    menu_claim_.on_switch(svc_);
    muted_ = true;
    menu_edges_.park();
    end_ps2_control();

    stop_motors();
    core_facts_scratch_.loaded = false;
}

void InputDecode::stop_motors() noexcept {
    rumble_test_.stop(rumble_, svc_);
    wheel_forces_.on_core_gone(rules_.roles.wheel_force, svc_);
}

void InputDecode::unpark() noexcept {
    if (pads_)
        pads_->on_resume();
    muted_ = false;
    menu_edges_.unpark();
}

bool InputDecode::parked() const noexcept {
    return muted_ && !(pads_ && pads_->bound());
}

void InputDecode::stop_pads() noexcept {
    if (pads_)
        pads_->on_stop();
}

infra::Tally InputDecode::decode_batch() {
    auto ready = std::exchange(ready_, Ex<os::EpollSet::Ready>{os::EpollSet::Ready{}});
    const bool rebuilt = rebuilt_;
    rebuilt_ = false;

    infra::Tally decoded{};
    bool published = false;
    bool lost = false;
    if (!muted_ && menu_claim_.serve(gates_.osd_visible || bridging_, svc_))
        level_owed_ = true;
    for (const auto e : ready->events()) {
        const ReadyFd fd_ready = drain_ready_fd(e);
        decoded.add(fd_ready.decoded);
        published = published || fd_ready.published;
        lost = lost || fd_ready.lost;
    }
    capture_.publish_frame(svc_.devices());
    if (decoded != infra::Tally{} || rebuilt || lost)
        publish_held_keys_();
    bt_idle_.serve(svc_.devices());
    roster_publisher_.refresh(svc_);
    serve_engines_();

    expect_maps_();

    if (pads_)
        pads_->serve();
    if (publish_pads_(published || rebuilt))
        tally_.events(decoded);

    if (pads_)
        pads_->serve();

    flush_mouse_();
    const Ps2Egress::Carrier to{.inbox = inbox_, .lw = pads_};
    const Ps2Egress::Flushed
        first = egress_.flush_ps2_frames_(muted_, gates_, keys_, kbd_, mouse_, to);
    gates_ = first.gates;
    publish_gates_();
    gates_ = egress_.sweep_dropped_keys_(gates_, keys_, kbd_);
    publish_gates_();
    egress_.note_dropped_mouse_(mouse_);
    const Ps2Egress::Flushed
        second = egress_.flush_ps2_frames_(muted_, gates_, keys_, kbd_, mouse_, to);
    gates_ = second.gates;
    publish_gates_();
    serve_sink_();

    if (!muted_)
        kick_for_landed_();
    counts_cell_.publish(counts());
    return decoded;
}

bool InputDecode::publish_pads_(bool reported) {
    PadEgress pads{inbox_, pads_};
    if (status_cell_)
        if (const auto word = status_reader_.take_if_changed(*status_cell_))
            status_ = *word;
    sticks_.publish(muted_, gates_, svc_, stick_routing_, status_, pads);
    dials_.publish(muted_, gates_, svc_, pads);

    const bool owed = std::exchange(level_owed_, false);
    if (!reported && !owed && !joy_.owes_publish(gates_, pads) && !autofire_.owes_publish())
        return false;
    joy_.publish(muted_, gates_, svc_, pads, autofire_, tally_);
    return true;
}

InputDecode::ReadyFd InputDecode::evict_(os::EpollSet::Event e) noexcept {
    ReadyFd out{};
    if (epoll_.evict(e.fd()))
        tally_.eviction();
    svc_.forget_held(e.fd());
    if (const std::optional<svc::DeviceSlot> slot = slot_on_(e.fd())) {
        const svc::input::InputDevice& d = *slot->among(svc_.devices());
        autofire_.on_gone(d, svc_.player_of(d));
    }
    out.lost = true;
    return out;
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
        return evict_(e);
    }
    auto got = svc_.on_fd_ready(fd);
    if (!got) {

        return evict_(e);
    }
    out.decoded = *got;
    if (fd == svc_.hotplug().fd()) {

        if (svc_.hotplug().take_pending()) {
            epoll_.note_hotplug_consumed();
            hotplug_.request();
        }
        return out;
    }
    const std::optional<svc::DeviceSlot> found = slot_on_(fd);
    if (!found)
        return out;
    const svc::DeviceSlot slot = *found;
    const infra::OptRef<svc::input::InputDevice> device = slot.among(svc_.devices());
    if (!device)
        return out;
    svc::input::InputDevice& d = *device;
    const bool is_mouse = d.is_mouse();
    if (!muted_)
        menu_claim_.take(d);
    bt_idle_.note_key(d);
    if (capture_.streams(d)) {

        capture_.note_frame(d);
        devices_[slot].prev_menu = d.report().menu_buttons;
        return out;
    }
    out.published = true;
    if (capture_.chord().takes(d)) {

        const svc::input::DeviceReport left = capture_.chord().take(d, devices_[slot].prev_menu);
        publish_from(left, is_mouse, slot, EngineRoute{});
        return out;
    }
    if (capture_.answer(d, slot))
        tally_.capture();
    const EngineRoute route = route_engines_(slot);

    const infra::OptRef<svc::input::InputDevice> after = slot.among(svc_.devices());
    if (!after)
        return out;
    const svc::input::DeviceReport report = after->report();
    publish_from(report, is_mouse, slot, route);
    return out;
}

std::optional<svc::DeviceSlot> InputDecode::slot_on_(int fd) const noexcept {
    std::size_t place = 0;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        if (d.fd() == fd)
            return svc::DeviceSlot::at(place);
        ++place;
    }
    return std::nullopt;
}

void InputDecode::on(const proto::LinkEvent::Ps2Control& c) {
    kbd_.accept_control(c.keyboard);
    mouse_.accept_control(c.mouse);
    lights_.set_guest_caps(kbd_.caps_led());
}

void InputDecode::on(const proto::LinkEvent::KeyboardLeds& w) noexcept {
    lights_.on_core_word(w.word);
}

void InputDecode::take_rumble_levels_() noexcept {
    if (!rumble_levels_)
        return;
    if (!rumble_levels_reader_.take_if_changed(*rumble_levels_, rumble_levels_scratch_))
        return;
    for (const svc::PlayerIndex p : svc::kPlayers) {
        const hal::LinkWord level = rumble_levels_scratch_.levels[p];
        if (level != rumble_.last_applied(p))
            rumble_.on_level(p, level, svc_);
    }
}

void InputDecode::on(const proto::LinkEvent::Ps2ControlEnded&) noexcept {
    end_ps2_control();
}

void InputDecode::on(const proto::LinkEvent::PolledFrame& w) noexcept {
    if (!core_facts_scratch_.loaded || core_facts_scratch_.policy().front_end)
        return;
    wheel_forces_.on(w, rules_.roles.wheel_force, svc_);
}

void InputDecode::on(const proto::LinkEvent::PolledWord& w) noexcept {
    switch (w.shape) {
        case proto::user_io::PollShape::RumblePoll:
            rumble_.on(w, svc_);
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
        case proto::user_io::PollShape::WheelForcePoll:
        case proto::user_io::PollShape::kCount:
            break;
    }
    link_event_misrouted_.add();
}

void InputDecode::end_ps2_control() noexcept {
    kbd_.end_control();
    mouse_.end_control();
    lights_.on_core_gone();
}

void InputDecode::misrouted(const proto::LinkEvent&) noexcept {
    TASTY_SEAT_BODY(InputDecode);
    link_event_misrouted_.add();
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

void InputDecode::publish_from(
    const svc::input::DeviceReport& r,
    bool is_mouse,
    svc::DeviceSlot slot,
    EngineRoute route
) {

    const KeyFocus focus = focus_;

    const bool one_hit = capture_.one_hit();
    DeviceInputState& state = devices_[slot];
    if (route.keys_to_router)
        key_router_.route(
            r,
            slot,
            KeyRouter::Ends{
                .grabbed = svc_.grabbed(),
                .focus = focus,
                .kbd = kbd_,
                .tally = tally_,
                .bridge = bridging_ && launcher_ ? infra::OptRef<LauncherKeyBridge>{launcher_->keys}
                                                 : infra::OptRef<LauncherKeyBridge>{},
                .sink = sink_
            },
            devices_,
            menu_edges_
        );
    else
        KeyRouter::note_withheld(r, state);

    if (!one_hit && route.osd_combo) {
        for (std::uint8_t i = 0; i < r.osd_makes; ++i) {
            if (!menu_edges_.push_joy_menu_edge(RawKeyEdge{kKeyF12, true, KeyIntent::Key}))
                break;
        }
        for (std::uint8_t i = 0; i < r.osd_breaks; ++i) {
            if (!menu_edges_.push_joy_menu_edge(RawKeyEdge{kKeyF12, false, KeyIntent::Key}))
                break;
        }
    }

    if (!is_mouse) {
        if (launcher_)
            launcher_->keys.pad(slot, r.menu_buttons);
        chords_.publish_joy_menu(r, focus, one_hit || bridging_, state.prev_menu, menu_edges_);
    }

    if (is_mouse) {

        if (svc_.grabbed() && route.pointer) {
            mouse_divider_.accumulate(r.motion);
        }

        mouse_divider_.note_buttons(svc_.mouse_button_level());
    }
}

InputDecode::EngineRoute InputDecode::route_engines_(svc::DeviceSlot slot) noexcept {
    EngineRoute route{};
    const svc::input::InputDevice& d = *slot.among(svc_.devices());
    const std::optional<svc::PlayerIndex> player = svc_.players().slot_of(d.identity());

    if (autofire_.on_report(d, svc_.player_of(d), gates_)
        || touchpad_toggle_.on_report(d, gates_.osd_visible, svc_))
        route.osd_combo = false;
    if (std::optional<svc::input::InputNotice> n = touchpad_toggle_.take_notice())
        device_notice_ = n;
    if (d.quirk() == svc::input::QuirkId::Mssp)
        route.pointer = false;
    joycon_gesture_.on_report(d, svc_.devices());
    if (player && core_facts_scratch_.loaded && core_facts_scratch_.policy().front_end)
        rumble_test_.on_report(d, *player, rumble_, svc_);
    if (kbd_emu_.on_report(d, mode_key_gate_())) {
        apply_kbd_emu_();
        show_mode_on_board_();
    }

    svc::input::InputDevice& after = *slot.among(svc_.devices());
    if (kbd_emu_.takes_keys(after, gates_.osd_visible))
        route.keys_to_router = false;
    if (mouse_emu_.on_report(after, kbd_emu_.mode(), gates_.osd_visible))
        route.keys_to_router = false;
    if (const std::optional<RawKeyEdge> reset = reset_watch_.on_report(after))
        (void)menu_edges_.push_ui_edge(*reset);
    if (std::optional<svc::input::InputNotice> n = after.engines().take_notice())
        device_notice_ = n;
    return route;
}

ModeKeyGate InputDecode::mode_key_gate_() const noexcept {
    const cores::HostPolicy& policy = core_facts_scratch_.policy();
    return ModeKeyGate{
        .takes_modes = core_facts_scratch_.loaded && !policy.front_end && !gates_.osd_visible,
        .core_owns_keyboard = kbd_.control_owned(),
        .gui_held = detail::gui_held(devices_),
        .alt_held = detail::alt_held(devices_),
        .num_lock_own = policy.keys.num_lock_own
    };
}

void InputDecode::apply_kbd_emu_() noexcept {
    if (svc_.set_kbd_emu(kbd_emu_.mode()))
        level_owed_ = true;
    lights_.set_mode(kbd_emu_.mode());
}

void InputDecode::show_mode_on_board_() noexcept {
    (void)inbox_.push(proto::LinkOp::SetBoardLeds{.word = board_leds_word(kbd_emu_.mode())});
}

void InputDecode::serve_lights_() noexcept {
    lights_.set_machine_caps(sink_ && sink_->caps_lit());
    const svc::input::LockLeds now = lights_.level();
    if (now == shown_lights_)
        return;
    svc_.show_lights(now);
    shown_lights_ = now;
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
    svc_.apply_deadzone_rules(rules_.deadzone_rules(), rules_.dpad_threshold);
    svc_.set_cfg_rumble(rules_.rumble);
    svc_.set_unique_mapping(rules_.unique_mapping);
    svc_.set_player_locks(rules_.locks);
    chords_.set_confirm(rules_.confirm);
    autofire_.set_rules(rules_.autofire);
    mouse_emu_.set_rules(rules_.pointer);
    svc_.set_pointer_rules(rules_.pointer);
    kbd_emu_.set_rules(rules_.roles);
    reset_watch_.set_rules(rules_.keyboard);
    mouse_divider_.set_throttle(rules_.pointer.throttle);
    roster_publisher_.set_unique_rows(rules_.unique_mapping);
    bt_idle_.set_after(rules_.bt_idle);
}

void InputDecode::take_players_reset_() noexcept {
    if (!players_reset_ || !players_reset_seen_.take(*players_reset_))
        return;
    svc_.reset_players();
    autofire_.reset();
    roster_publisher_.owe();
    level_owed_ = true;
}

InputDecode::Counts InputDecode::counts() const noexcept {
    Counts c{};
    c.rounds = infra::Tally{tally_.rounds()};
    c.events = infra::Tally{tally_.events()};
    c.keys_published = infra::Tally{tally_.keys_published()};
    c.keys_emitted = infra::Tally{tally_.keys_emitted()};
    c.mouse_packets = infra::Tally{tally_.mouse_packets()};
    c.kicks = infra::Tally{tally_.kicks()};
    c.fd_evictions = infra::Tally{tally_.evictions()};
    c.registered.set(infra::Tally{epoll_.registered()});
    c.joy_seen = tally_.joy_seen();
    c.joy_players = tally_.joy_players();
    c.captures = infra::Tally{tally_.captures()};
    c.keys = keys_;
    c.keys.menu_keys = menu_edges_.pushed();
    c.keys.menu_keys_dropped = menu_edges_.dropped();
    c.service = svc_.counters().record();
    c.dials = dials_.counts();
    return c;
}

}
