// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/storage_service.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "infra/byte_view.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/save_slot_rule.h"
#include "proto/storage_completion_dispatch.h"
#include "proto/storage_request_dispatch.h"
#include "svc/blank_save.h"

namespace mister::svc {

namespace {

proto::StorageStatus status_of(Errc e) noexcept {
    switch (e) {
        case Errc::not_found:
            return proto::StorageStatus::NotFound;
        case Errc::short_read:
            return proto::StorageStatus::ShortRead;
        case Errc::short_write:
            return proto::StorageStatus::ShortWrite;
        case Errc::bad_format:
            return proto::StorageStatus::BadFormat;
        case Errc::io:
        case Errc::os:
        case Errc::mount_failed:
        case Errc::timeout:
            return proto::StorageStatus::Io;
        case Errc::spi_timeout:
        case Errc::spi_nak:
        case Errc::fpga_not_ready:
        case Errc::bad_confstr:
        case Errc::bad_opcode:
        case Errc::slot_range:
        case Errc::negotiation:
        case Errc::mmap_failed:
        case Errc::uio_open:
        case Errc::dt_missing:
        case Errc::bridge_state:
        case Errc::core_load:
        case Errc::cancelled:
        case Errc::would_block:
        case Errc::unimplemented:
        case Errc::aperture_range:
        case Errc::stale:
        case Errc::busy:
        case Errc::seat_absent:
        case Errc::contract:
        case Errc::choice_needed:
        case Errc::link_absent:
        case Errc::dev_mem_renounced:
        case Errc::base_mismatch:
        case Errc::fabric_memory:
        case Errc::manifest_missing:
        case Errc::manifest_unusable:
        case Errc::manifest_mismatch:
        case Errc::manifest_unknown_map:
        case Errc::link_blocks_removed:
        case Errc::link_osd_removed:
        case Errc::link_events_removed:
        case Errc::link_pads_removed:
        case Errc::inherited_run:
            return proto::StorageStatus::Refused;
    }

    return proto::StorageStatus::Refused;
}

[[nodiscard]] StorageService::Outcome from(Error e) noexcept {
    return StorageService::Outcome{status_of(e.code), e};
}

}

namespace {

using Req = proto::StorageRequest;
using Cmp = proto::StorageCompletion;

Cmp::Head answer_head(const Req::Head& h, const StorageService::Outcome& o) noexcept {
    return Cmp::Head{h.seq, h.slot, o.status, {}, o.fault};
}

enum class Stamp : std::uint8_t {
    Bound,
    Staged,
    Unbind,
};

struct Admit {
    Req::Head head{};
    bool known = false;
    bool data = false;
    Stamp stamp = Stamp::Bound;
};

struct AdmitReader {
    using Result = Admit;

    Admit on(const Req::Fetch&, const Req::Head& h) const noexcept {
        return {h, true, true, Stamp::Bound};
    }

    Admit on(const Req::ReadAhead&, const Req::Head& h) const noexcept {
        return {h, true, true, Stamp::Bound};
    }

    Admit on(const Req::Write&, const Req::Head& h) const noexcept {
        return {h, true, true, Stamp::Bound};
    }

    Admit on(const Req::Create&, const Req::Head& h) const noexcept {
        return {h, true, true, Stamp::Bound};
    }

    Admit on(const Req::Flush&, const Req::Head& h) const noexcept {
        return {h, true, false, Stamp::Bound};
    }

    Admit on(const Req::Attach&, const Req::Head& h) const noexcept {
        return {h, true, false, Stamp::Staged};
    }

    Admit on(const Req::Detach&, const Req::Head& h) const noexcept {
        return {h, true, false, Stamp::Unbind};
    }

    Admit misrouted(const Req&) const noexcept { return {}; }
};

static_assert(proto::StorageRequestSink<AdmitReader>);

template <class T>
[[nodiscard]] constexpr std::span<T> clamped_extent(
    std::span<T> whole,
    std::uint32_t bytes
) noexcept {
    return whole.first(std::min<std::size_t>(whole.size(), static_cast<std::size_t>(bytes)));
}

}

static_assert(proto::StorageRequestSink<StorageService, StorageService::Work>);

infra::OptRef<IStorageBackend> StorageService::live_(
    proto::SlotIndex slot,
    const Work& w
) const noexcept {
    const auto served = io_.slots.find(slot);
    if (!served || !served->serves(w.gen))
        return {};
    return served->save().file;
}

void StorageService::on(const Req::Fetch& a, const Req::Head& h, Work& w) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    Cmp::Fetch c{};
    Outcome o{};
    if (!w.arena) {
        o = from(infra::refused(Errc::contract));
    } else if (const auto live = live_(h.slot, w); !live) {

        w.arena->window = proto::ResidentWindow::substitute();
        o = from(infra::refused(Errc::stale));
    } else {
        live->note_tag(h.tag);
        switch (a.space) {
            case proto::ImageSpace::Bytes:
                o = fetch_bytes_(a, h, *w.arena, *live);
                break;
            case proto::ImageSpace::Track:
                o = fetch_track_(a, *w.arena, *live);
                break;
        }
    }
    finish_(o, w, infra::make<Cmp>(c, answer_head(h, o)));
}

StorageService::Outcome StorageService::fetch_bytes_(
    const Req::Fetch& a,
    const Req::Head& h,
    SlotArena& arena,
    IStorageBackend& b
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    const std::span<std::uint8_t> whole = arena.bytes;
    auto n = b.read_at(a.block_size.position_of(a.base), infra::byte_cast<std::byte>(whole));
    const ISaveFilesOnIo::Save& save = io_.slots[h.slot].save();
    const proto::SaveSlotRule rule = proto::SaveSlotRule::at_mount(
        save.extent.has_value(),
        save.extent.value_or(proto::FileSize{}),
        save.mount
    );

    if (!n && n.error().code == Errc::not_found && rule.deferred_create) {
        svc::fill_absent(save.blank, a.base, whole);
        arena.window = proto::ResidentWindow::image(
            a.base,
            a.block_size,
            proto::ResidentBytes::staging()
        );
        return {};
    }
    if (!n) {
        arena.window = proto::ResidentWindow::substitute();
        return from(n.error());
    }

    const infra::ByteCount got = *n;
    got.zero_past_in(whole);
    arena.window = !got.empty()
        ? proto::ResidentWindow::image(a.base, a.block_size, proto::ResidentBytes::of(got))
        : proto::ResidentWindow::substitute();
    return {};
}

StorageService::Outcome StorageService::fetch_track_(
    const Req::Fetch& a,
    SlotArena& arena,
    IStorageBackend& b
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    ITrackBackend* const tracks = b.track_capability();
    if (tracks == nullptr) {
        arena.window = proto::ResidentWindow::substitute();
        return from(infra::refused(Errc::unimplemented));
    }
    const proto::TrackShape::Ask ask{a.base, a.units};
    auto n = tracks->read_track(
        ask,
        infra::byte_cast<std::byte>(std::span<std::uint8_t>{arena.bytes})
    );
    if (!n || n->empty()) {
        arena.window = proto::ResidentWindow::substitute();
        return n ? Outcome{} : from(n.error());
    }
    arena.window = proto::ResidentWindow::track(ask, a.block_size, proto::ResidentBytes::of(*n));
    return {};
}

void StorageService::on(const Req::ReadAhead& a, const Req::Head& h, Work& w) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    Cmp::ReadAhead c{};
    Outcome o{};
    if (!w.arena) {
        o = from(infra::refused(Errc::contract));
    } else if (const auto live = live_(h.slot, w); !live) {

        o = from(infra::refused(Errc::stale));
    } else {
        IStorageBackend& b = *live;
        b.note_tag(h.tag);
        const std::span<std::uint8_t> whole = w.arena->bytes;
        auto n = b.read_at(a.block_size.position_of(a.base), infra::byte_cast<std::byte>(whole));
        if (!n) {
            o = from(n.error());
        } else {
            const infra::ByteCount got = *n;
            got.zero_past_in(whole);
            if (!got.empty())
                w.arena->window = proto::ResidentWindow::image(
                    a.base,
                    a.block_size,
                    proto::ResidentBytes::of(got)
                );
        }
    }
    finish_(o, w, infra::make<Cmp>(c, answer_head(h, o)));
}

void StorageService::on(const Req::Write& a, const Req::Head& h, Work& w) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    Cmp::Write c{};
    Outcome o{};
    if (!w.arena) {
        o = from(infra::refused(Errc::contract));
    } else if (const auto live = live_(h.slot, w); !live) {
        o = from(infra::refused(Errc::stale));
    } else {
        IStorageBackend& b = *live;
        b.note_tag(h.tag);
        const std::span<const std::uint8_t> whole = w.arena->bytes;
        const std::span<const std::uint8_t> want = clamped_extent(whole, a.bytes);
        switch (a.space) {
            case proto::ImageSpace::Bytes: {
                auto n = b.write_at(a.offset, infra::byte_cast<const std::byte>(want));
                if (!n) {
                    o = from(n.error());
                } else if (*n != infra::ByteCount{want.size()}) {

                    o = from(proto::FileSize::of(*n).refusal(Errc::short_write, ERR_SITE()));
                } else {
                    c.end = a.offset + proto::FileSize::of(*n) - proto::kFileStart;
                }
                break;
            }
            case proto::ImageSpace::Track: {

                ITrackBackend* const tracks = b.track_capability();
                if (tracks == nullptr) {
                    o = from(infra::refused(Errc::unimplemented));
                    break;
                }
                const proto::TrackShape::Ask ask = tracks->track_shape().written_ask(
                    a.offset,
                    proto::FileSize::of(want)
                );
                if (auto r = tracks->write_track(ask, infra::byte_cast<const std::byte>(want)); !r)
                    o = from(r.error());
                break;
            }
        }
    }
    finish_(o, w, infra::make<Cmp>(c, answer_head(h, o)));
}

void StorageService::on(const Req::Create& a, const Req::Head& h, Work& w) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    Cmp::Create c{};
    Outcome o{};
    if (!w.arena) {
        o = from(infra::refused(Errc::contract));
    } else if (const auto live = live_(h.slot, w); !live) {
        o = from(infra::refused(Errc::stale));
    } else {
        IStorageBackend& b = *live;
        b.note_tag(h.tag);
        ISaveBackend* const saves = b.save_capability();
        if (saves == nullptr) {
            o = from(infra::refused(Errc::unimplemented));
        } else {
            const std::span<std::uint8_t> whole = w.arena->bytes;
            const std::span<std::uint8_t> ask = clamped_extent(whole, a.bytes);
            auto e = saves->create(infra::byte_cast<const std::byte>(ask));
            if (e) {
                c.size = *e;
                c.bytes = static_cast<std::uint32_t>(ask.size());
            } else {
                o = from(e.error());
            }
        }
    }
    finish_(o, w, infra::make<Cmp>(c, answer_head(h, o)));
}

void StorageService::on(const Req::Flush&, const Req::Head& h, Work& w) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    Outcome o{};
    if (const auto live = live_(h.slot, w); !live) {
        o = from(infra::refused(Errc::stale));
    } else {
        IStorageBackend& b = *live;
        b.note_tag(h.tag);
        if (ISaveBackend* const saves = b.save_capability()) {
            if (auto e = saves->flush(); !e)
                o = from(e.error());
        }
    }
    finish_(o, w, infra::make<Cmp>(Cmp::Flush{}, answer_head(h, o)));
}

void StorageService::on(const Req::Attach& a, const Req::Head& h, Work& w) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    Cmp::Attach c{};
    Outcome o{};
    const auto served = io_.slots.find(h.slot);
    const infra::OptRef<IStorageBackend> file = w.hand ? w.hand->backend
                                                       : infra::OptRef<IStorageBackend>{};
    if (!served || !file) {
        o = from(infra::refused(Errc::contract));
    } else {
        served->serve(w.gen);

        Ex<proto::FileSize> e = std::unexpected(infra::refused(Errc::unimplemented));
        if (a.mount == proto::MountClass::Save) {
            if (ISaveBackend* const saves = file->save_capability())
                e = saves->open_save_extent(h.slot, w.hand->order, w.blank);
            else
                e = file->open_extent(h.slot, w.hand->order);
        } else {
            e = file->open_extent(h.slot, w.hand->order);
        }
        if (e) {
            c.size = *e;
            c.access = file->media_access();
            if (ITrackBackend* const tracks = file->track_capability())
                c.track = tracks->track_shape();
        } else {
            o = from(e.error());
        }
        served->attached(file, e ? std::optional{*e} : std::nullopt, a.mount, w.blank, h.seq);
    }
    finish_(o, w, infra::make<Cmp>(c, answer_head(h, o)));
}

void StorageService::on(const Req::Detach&, const Req::Head& h, Work& w) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    Outcome o{};
    const auto served = io_.slots.find(h.slot);
    if (!served || !w.hand) {
        o = from(infra::refused(Errc::contract));
    } else {

        const infra::OptRef<IStorageBackend> file = served->serves(w.hand->ends)
            ? served->save().file
            : infra::OptRef<IStorageBackend>{};

        served->serve(w.gen);

        if (file) {
            if (ISaveBackend* const saves = file->save_capability())
                if (auto e = saves->flush(); !e)
                    o = from(e.error());
        }

        if (file)
            file->release(h.slot);
        served->detached();
    }
    finish_(o, w, infra::make<Cmp>(Cmp::Detach{}, answer_head(h, o)));
}

void StorageService::misrouted(const Req&, Work&) noexcept {
    request_misrouted_.add();
}

void StorageService::finish_(const Outcome& o, Work& w, const Cmp& c) noexcept {
    if (o.status != proto::StorageStatus::Ok)
        errors_.add();
    w.answer = c;
    w.performed = true;
    completions_.add();
}

void StorageService::perform_(const Req& ask, Work& w) noexcept {
    infra::dispatch<proto::StorageRequestRoutes>(ask, *this, w);
}

bool StorageService::held_() const noexcept {
    return ctl_.outbound() != 0 && floors_ && floors_->write_open();
}

void StorageService::serve() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    if (!held_())
        serve_one_();
}

void StorageService::on_stop() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);

    for (std::size_t n = Ctl::capacity() + Data::capacity(); n != 0 && !quiescent(); --n)
        serve_one_();
}

void StorageService::serve_one_() noexcept {
    if (Ctl::Job j = ctl_.take()) {
        Work w{
            infra::OptRef<SlotArena>{},
            j->answer,
            j->gen,
            infra::OptRef<const BlockCtl>{*j},
            j->blank
        };
        perform_(j->ask, w);
        if (w.performed) {
            j->answer = w.answer;
            j.complete();
        }
        return;
    }
    if (Data::Job j = data_.take()) {
        const Req ask = j->ask;
        Work w{infra::OptRef<SlotArena>{*j}, j->answer, j->gen};
        perform_(ask, w);
        if (w.performed) {
            j->answer = w.answer;
            j.complete();
        }
    }
}

bool StorageService::idle() const noexcept {
    return held_() || quiescent();
}

bool StorageService::quiescent() const noexcept {
    return data_.outbound() == 0 && ctl_.outbound() == 0;
}

StorageService::~StorageService() {

    const SeatScope as_rt{SeatTag::RT};
    for (auto& slot : rt_.slots)
        slot.drop_hands();
}

void StorageService::own_all_() noexcept {
    if (rt_.owned)
        return;
    rt_.owned = true;
    for (std::size_t n = 0; n < Data::capacity(); ++n) {
        Data::Loan l = data_.acquire();

        const auto slot = data_.index_of(l);
        if (!slot)
            break;
        rt_.slots[xthread::index_as<proto::SlotIndex>(*slot)].hand() = std::move(l);
    }
    for (std::size_t n = 0; n < Ctl::capacity(); ++n) {
        Ctl::Loan l = ctl_.acquire();
        const auto slot = ctl_.index_of(l);
        if (!slot)
            break;
        const proto::SlotIndex i = xthread::index_as<proto::SlotIndex>(*slot);
        rt_.slots[i].ctl() = std::move(l);
    }
}

bool StorageService::home_(proto::SlotIndex slot) const noexcept {
    if (!rt_.owned)
        return true;
    return rt_.slots[slot].home();
}

std::optional<proto::StorageSeq> StorageService::submit(const proto::StorageRequest& req) noexcept {
    AdmitReader reader{};
    const Admit a = infra::dispatch<proto::StorageRequestRoutes>(req, reader);

    if (!a.known || !rt_.slots.find(a.head.slot) || a.head.seq == proto::StorageSeq::kRefused) {
        refusals_.add();
        return std::nullopt;
    }
    own_all_();
    Rt::Slot& bind = rt_.slots[a.head.slot];
    if (a.data) {

        Data::Loan& l = bind.hand();
        if (!l) {
            refusals_.add();
            return std::nullopt;
        }
        l->ask = req;
        l->gen = bind.gen();

        l->window = proto::ResidentWindow{};
        data_.send(std::move(l));
    } else {
        Ctl::Loan& l = bind.ctl();
        if (!l) {
            refusals_.add();
            return std::nullopt;
        }
        l->ask = req;
        switch (a.stamp) {
            case Stamp::Staged:

                l->backend = bind.stage();
                if (bind.stage()) {
                    bind.stage().reset();
                    bind.next_bind();
                }
                break;
            case Stamp::Unbind:

                l->ends = bind.gen();
                bind.stage().reset();
                l->order.clear();
                l->blank.reset();
                bind.next_bind();
                break;
            case Stamp::Bound:
                break;
        }
        l->gen = bind.gen();
        ctl_.send(std::move(l));
    }
    submits_.add();
    const auto depth = static_cast<std::uint32_t>(data_.outbound() + ctl_.outbound());
    if (depth > depth_max_.get())
        depth_max_.set(depth);
    return a.head.seq;
}

std::optional<proto::StorageCompletion> StorageService::reap() noexcept {
    own_all_();

    for (std::size_t n = 0; n < Ctl::capacity() + Data::capacity(); ++n) {
        bool completed = false;
        Cmp c{};
        if (Ctl::Loan l = ctl_.reap()) {

            const proto::SlotIndex slot = xthread::index_as<proto::SlotIndex>(*ctl_.index_of(l));
            completed = l.completed();
            if (completed)
                c = l->answer;
            l->backend.reset();
            rt_.slots[slot].ctl() = std::move(l);
        } else if (Data::Loan d = data_.reap()) {

            const proto::SlotIndex slot = xthread::index_as<proto::SlotIndex>(*data_.index_of(d));
            completed = d.completed();
            if (completed)
                c = d->answer;
            rt_.slots[slot].hand() = std::move(d);
        } else {
            return std::nullopt;
        }
        if (!completed) {
            abandoned_.add(1);
            continue;
        }
        return c;
    }
    return std::nullopt;
}

StorageService::HandsOut StorageService::hands_out() const noexcept {
    HandsOut out{};
    if (!rt_.owned)
        return out;
    for (std::uint8_t i = 0; i < kSlots; ++i) {
        const proto::SlotIndex slot{i};
        const Rt::Slot& s = rt_.slots[slot];
        if (!s.hand())
            out.data = out.data.with(slot);
        if (!s.ctl())
            out.ctl = out.ctl.with(slot);
    }
    return out;
}

std::optional<StorageService::HomeWindow> StorageService::window(
    proto::SlotIndex slot
) const noexcept {
    if (!rt_.slots.find(slot))
        return std::nullopt;

    if (!rt_.owned)
        return HomeWindow{};
    const Data::Loan& l = rt_.slots[slot].hand();
    if (!l)
        return std::nullopt;
    return HomeWindow{.window = l->window, .bytes = std::span<const std::uint8_t>{l->bytes}};
}

std::span<std::uint8_t> StorageService::claim(proto::SlotIndex slot) noexcept {
    if (!rt_.slots.find(slot))
        return {};
    own_all_();
    Data::Loan& l = rt_.slots[slot].hand();
    if (!l)
        return {};
    l->window = proto::ResidentWindow{};
    return std::span<std::uint8_t>{l->bytes};
}

void StorageService::install(proto::SlotIndex slot, const proto::ResidentWindow& window) noexcept {
    if (!rt_.slots.find(slot))
        return;
    own_all_();
    Data::Loan& l = rt_.slots[slot].hand();
    if (!l)
        return;
    l->window = window;
}

bool StorageService::stage_backend(
    proto::SlotIndex slot,
    IStorageBackend& backend,
    std::span<const std::byte> order,
    infra::OptRef<const BlankSaveSpec> blank
) noexcept {
    return stage_(slot, backend, order, StageRiders{.blank = blank});
}

bool StorageService::stage_image(
    proto::SlotIndex slot,
    IStorageBackend& backend,
    std::span<const std::byte> order,
    std::span<const DiskFormatRow> formats
) noexcept {
    return stage_(slot, backend, order, StageRiders{.formats = formats});
}

bool StorageService::stage_(
    proto::SlotIndex slot,
    IStorageBackend& backend,
    std::span<const std::byte> order,
    const StageRiders& riders
) noexcept {

    if (!rt_.slots.find(slot) || !home_(slot) || order.size() > kStorageOrderBytes) {
        refusals_.add();
        return false;
    }
    own_all_();
    Rt::Slot& bind = rt_.slots[slot];
    BlockCtl& hand = *bind.ctl();
    infra::OptRef<IStorageBackend>& staged = bind.stage();

    if (staged && &*staged == &backend) {
        set_order_(hand, order, riders);
        return true;
    }
    if (staged) {
        refusals_.add();
        return false;
    }
    staged = infra::OptRef<IStorageBackend>{backend};
    set_order_(hand, order, riders);
    return true;
}

void StorageService::set_order_(
    BlockCtl& hand,
    std::span<const std::byte> order,
    const StageRiders& riders
) noexcept {
    (void)hand.order.set(order, riders.formats);
    hand.blank = riders.blank;
}

bool StorageService::release_slot(proto::SlotIndex slot) noexcept {
    if (!rt_.slots.find(slot))
        return false;
    if (!home_(slot)) {
        refusals_.add();
        return false;
    }
    Rt::Slot& bind = rt_.slots[slot];
    if (rt_.owned) {
        bind.ctl()->order.clear();
        bind.ctl()->blank.reset();
    }
    bind.stage().reset();
    bind.next_bind();
    return true;
}

bool StorageService::quiesced() const noexcept {
    const auto d = data_.census();
    const auto c = ctl_.census();
    return d.idle + d.held_by_owner == d.live && c.idle + c.held_by_owner == c.live;
}

ISaveFilesOnIo::Save StorageService::save_on_io(proto::SlotIndex slot) const noexcept {
    TASTY_SEAT_BODY_MEDIATOR(StorageService, A);
    const auto served = io_.slots.find(slot);
    if (!served)
        return {};
    return served->save();
}

}
