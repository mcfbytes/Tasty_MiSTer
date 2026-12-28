// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_state_attach.h"

#include <utility>

#include "app/event.h"
#include "infra/xthread/polled.h"
#include "infra/prelude.h"
#include "svc/file.h"

namespace mister::app {

SaveStateAttach::SaveStateAttach(const Wiring& w) noexcept
    : asks_(w.asks),
      facts_cell_(w.facts),
      copy_(w.copy),
      aperture_(w.aperture),
      toast_(w.toast),
      files_(w.vfs),
      io_map_(w.map),
      ui_map_(w.ui_map),
      chan_(w.io_wake, xthread::Polled{}),
      ui_(w.aperture,
          proto::link::SaveStateEngine::Environment{
              files_,
              w.clock,
              ui_map_,
              infra::OptRef<proto::link::SaveStateEngine::ISaveToast>{*this}
          }) {}

Ex<std::size_t> SaveStateAttach::Files::read_at(
    std::string_view path,
    proto::FileOffset at,
    std::span<std::byte> dst
) {
    auto f = vfs_.open(path, svc::OpenMode::Read);

    if (!f)
        return std::unexpected(f.error());
    std::span<std::byte> left = dst;
    while (!left.empty()) {
        auto n = (*f)->read_at(at, left);
        if (!n)
            return std::unexpected(n.error());
        if (n->empty())
            break;
        at += proto::FileSize::of(*n);
        left = n->past_in(left);
    }
    return dst.size() - left.size();
}

Ex<void> SaveStateAttach::Files::write_all_sync(
    std::string_view path,
    std::span<const std::byte> src
) {
    return card_.replace_file(path, src);
}

void SaveStateAttach::start() noexcept {
    seat_assert<SeatTag::Ui>(ERR_SITE(), "SaveStateAttach::start off T-UI");
    facts_cell_.publish(ui_.facts);
}

void SaveStateAttach::tick() noexcept {
    seat_assert<SeatTag::Ui>(ERR_SITE(), "SaveStateAttach::tick off T-UI");
    if (ui_.out) {
        reap_();
        return;
    }
    if (const auto ask = asks_.pop()) {
        take_ask_(*ask);
        return;
    }
    if (ui_.facts.live)
        scan_();
}

void SaveStateAttach::take_ask_(const Ask& ask) noexcept {
    copy_.invalidate();
    ui_.held = ask.act;
    ui_.facts.live = false;
    const proto::SaveTarget target{
        ask.folder.view(),
        ask.rom_path.view(),
        ask.load_hint == cores::LoadHint::XmlManifest
    };
    if (!ui_.engine.arm(target) || !ui_.engine.window_valid(ask.decl)) {
        ui_.engine.disarm();
        answer_(false);
        return;
    }
    auto loan = chan_.acquire();
    if (!loan) {
        ui_.engine.disarm();
        answer_(false);
        return;
    }
    loan->decl = ask.decl;
    loan->folder = ask.folder;
    loan->former = ask.former;
    loan->rom_path = ask.rom_path;
    loan->load_hint = ask.load_hint;
    loan->ok = false;
    loan->aborted = false;
    loan->abort_at = ui_.abort_level;
    loan->err = Error{Errc::io, infra::kNoSite, 0};
    chan_.send(std::move(loan));
    ui_.out = true;
}

void SaveStateAttach::reap_() noexcept {
    auto done = chan_.reap();
    if (!done)
        return;
    ui_.out = false;

    const bool stale = done->abort_at != ui_.abort_level;
    bool attached = done.completed() && done->ok && !stale;
    if (done.completed() && done->aborted)
        ui_.facts.prime_aborts.add();

    if (attached) {
        attached = (ui_.engine.mapped() ? ui_.engine.rebind(done->decl)
                                        : ui_.engine.attach(done->decl))
                       .has_value();
    }
    if (!attached)
        ui_.engine.disarm();
    answer_(attached);
}

void SaveStateAttach::answer_(bool attached) noexcept {
    ui_.facts.live = attached;
    if (!attached)
        ui_.facts.refusals.add();
    ui_.facts.answered = ui_.held;
    ui_.facts.saves_written.set(ui_.engine.saves_written());
    ui_.facts.write_failures.set(ui_.engine.write_failures());
    facts_cell_.publish(ui_.facts);
}

void SaveStateAttach::scan_() noexcept {
    struct LowerOnExit {
        SaveStateAttach& self;

        ~LowerOnExit() {
            if (!self.ui_.raised)
                return;
            self.ui_.raised = false;
            self.copy_.publish(cores::SaveCopyLevel{});
        }
    };

    {
        const LowerOnExit lower{*this};
        (void)ui_.engine.poll();
    }
    if (ui_.engine.saves_written() == ui_.facts.saves_written
        && ui_.engine.write_failures() == ui_.facts.write_failures)
        return;
    ui_.facts.saves_written.set(ui_.engine.saves_written());
    ui_.facts.write_failures.set(ui_.engine.write_failures());
    facts_cell_.publish(ui_.facts);
}

void SaveStateAttach::on_save(proto::StateSlot) {
    seat_assert<SeatTag::Ui>(ERR_SITE(), "SaveStateAttach::on_save off T-UI");
    ui_.raised = true;
    copy_.publish(cores::SaveCopyLevel{.writing = true});
    if (!toast_)
        return;
    toast_->deliver(
        infra::make<Event>(
            Event::InfoRequest{.id = InfoId::SavingState},
            Event::Head{ERR_SITE(), {}, kUncaused}
        )
    );
}

void SaveStateAttach::on_ui_pause() noexcept {
    seat_assert<SeatTag::Ui>(ERR_SITE(), "SaveStateAttach::on_ui_pause off T-UI");
    copy_.invalidate();
    ui_.raised = false;
    if (ui_.out) {
        ui_.abort_level = ui_.abort_level.next();
        abort_.publish(ui_.abort_level);
    }

    ui_.engine.disarm();
    (void)ui_.engine.detach();

    infra::Tally dropped{};
    while (const auto ask = asks_.pop()) {
        ui_.held = ask->act;
        dropped.add();
    }
    if (dropped == infra::Tally{} && !ui_.facts.live)
        return;
    ui_.facts.live = false;
    ui_.facts.refusals.add(dropped);
    if (dropped != infra::Tally{})
        ui_.facts.answered = ui_.held;
    facts_cell_.publish(ui_.facts);
}

void SaveStateAttach::finish_(bool ok, Error err) noexcept {
    io_.primer.end();
    io_.job->ok = ok;
    io_.job->err = err;
    io_.job.complete();
    io_.job = Chan::Job{};
}

void SaveStateAttach::serve() noexcept {
    seat_assert<SeatTag::Io>(ERR_SITE(), "SaveStateAttach::serve off T-IO");
    const proto::link::SavePrimer::Env env{files_, io_map_};
    if (!io_.job) {
        io_.job = chan_.take();
        if (!io_.job)
            return;
        const PrimeOrder& order = *io_.job;
        const proto::SaveTarget target{
            order.folder.view(),
            order.rom_path.view(),
            order.load_hint == cores::LoadHint::XmlManifest,
            order.former.view()
        };
        if (auto begun = io_.primer.begin(env, target, order.decl, aperture_); !begun)
            finish_(false, begun.error());
        return;
    }
    if (abort_.sample().value != io_.job->abort_at) {
        io_.job->aborted = true;
        finish_(false, Error{Errc::cancelled, ERR_SITE(), 0});
        return;
    }
    auto more = io_.primer.step(env);
    if (!more) {
        finish_(false, more.error());
        return;
    }
    if (!*more)
        finish_(true, Error{Errc::io, infra::kNoSite, 0});
}

bool SaveStateAttach::idle() const noexcept {
    return !io_.job && chan_.outbound() == 0;
}

}
