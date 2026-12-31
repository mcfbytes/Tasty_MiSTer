// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/disk_relay.h"

#include <concepts>
#include <initializer_list>
#include <span>
#include <utility>

#include "hal/link_halves.h"
#include "hal/reg_word.h"
#include "hal/spi_transport.h"
#include "infra/affine.h"
#include "infra/indexed_array.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/link/capture_frame.h"
#include "proto/link/frame_ticket.h"
#include "proto/link/link.h"
#include "proto/link/link_sel_carriers.h"
#include "proto/link/poll_frame_read.h"
#include "proto/link_frame.h"

namespace mister::app {

namespace {

using Ask = DiskSlot::Ask;

[[nodiscard]] Ask ask_of(const auto& alt, RelayStamp stamp) noexcept {
    return infra::make<Ask>(alt, stamp);
}

constexpr proto::FioWordCount kPieceHeadWords{2};

class ActWords {
public:
    ActWords(std::span<const std::byte> bytes, hal::Width framing) noexcept
        : rest_(bytes),
          framing_(framing) {}

    [[nodiscard]] bool left() const noexcept { return !rest_.empty(); }

    [[nodiscard]] hal::LinkWord next() noexcept {
        if (framing_ == hal::Width::Byte) {
            const hal::LinkWord word = hal::LinkWord::of_byte(rest_.front());
            rest_ = rest_.subspan(1);
            return word;
        }
        const hal::LinkWord word = hal::LinkWord::load_le(
            rest_.first<proto::DiskAct::kWordBytes>()
        );
        rest_ = rest_.subspan(proto::DiskAct::kWordBytes);
        return word;
    }

private:
    std::span<const std::byte> rest_;
    hal::Width framing_;
};

template <class Beat>
[[nodiscard]] bool read_words(std::span<std::byte> into, hal::Width framing, Beat&& beat) {
    const bool one_byte_a_word = framing == hal::Width::Byte;
    const std::size_t step = one_byte_a_word ? 1u : proto::DiskAct::kWordBytes;
    for (std::size_t i = 0; i < into.size(); i += step) {
        const Ex<hal::LinkWord> r = beat();
        if (!r)
            return false;
        if (one_byte_a_word) {
            into[i] = r->low_lane();
        } else {
            r->store_le(into.subspan(i).first<proto::DiskAct::kWordBytes>());
        }
    }
    return true;
}

struct HeldLegs {
    template <class A>
    static constexpr bool routed = std::same_as<A, Ask::Command>
        || std::same_as<A, Ask::Resume>
        || std::same_as<A, Ask::Attach>;
};

}

void DiskRelay::service_rt(proto::link::Link& link, const proto::DiskPollProgram& poll) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    const bool was_open = rt_.command_open;
    return_played_();

    if (ring_plays_())
        return;
    if (!turns_.begin(row_.protocol))
        return;
    land_next_(&link);
    if (!send_orders_())
        return;
    if (was_open || rt_.command_open)
        return;
    const std::uint32_t lent_before = rt_.lent.get();
    if (!poll_(link, poll))
        return;
    write_standing_(link);

    if (rt_.lent.get() == lent_before && !rt_.command_open && turns_.pass_idle(row_.protocol)) {
        rt_.idle_passes.add();
    }
}

void DiskRelay::follow_rt() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    if (row_.lane && row_.lane->joins && rt_.command_open)
        land_next_(nullptr);
}

void DiskRelay::land_next_(proto::link::Link* link) noexcept {
    if (held_) {
        Chan::Loan l = std::move(*held_);
        held_.reset();
        land_(std::move(l), link);
    } else if (Chan::Loan l = chan_.reap()) {
        land_(std::move(l), link);
    }
}

void DiskRelay::return_played_() noexcept {
    if (!unplayed_)
        return;
    using proto::link::FramePlay;
    switch (rt_.frames ? rt_.frames->play_of(unplayed_->frame) : FramePlay::Abandoned) {
        case FramePlay::Waiting:
            return;
        case FramePlay::Played: {
            Chan::Loan l = std::move(unplayed_->slot);
            unplayed_.reset();
            resume_(std::move(l));
            return;
        }
        case FramePlay::Abandoned:
            unplayed_.reset();
            rt_.abandoned.add();
            close_command_();
            return;
    }
}

void DiskRelay::see_played(os::RawMonotonicClock::time_point round_at) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    if (!rt_.published)
        return;
    using proto::link::FramePlay;
    switch (rt_.frames ? rt_.frames->play_of(rt_.published->frame) : FramePlay::Abandoned) {
        case FramePlay::Waiting:
            return;
        case FramePlay::Played:
            rt_.lane_play.add(round_at - rt_.published->at);
            break;
        case FramePlay::Abandoned:
            break;
    }
    rt_.published.reset();
}

void DiskRelay::resume_(Chan::Loan&& l) noexcept {
    l->ask = ask_of(Ask::Resume{}, rt_.stamp);
    l->act = {};
    chan_.send(std::move(l));
}

proto::FioWordCount DiskRelay::take_round_words() noexcept {
    return rt_.round_words.take();
}

infra::OptRef<DiskRelay::Order> DiskRelay::order_of_(proto::DiskUnit unit) noexcept {
    if (!row_.units.contains(unit))
        return {};
    return rt_.orders.find(unit);
}

void DiskRelay::order_bind(proto::DiskUnit unit, std::string_view path) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    const infra::OptRef<Order> order = order_of_(unit);
    if (!order)
        return;
    Order& o = *order;
    do
        ++o.seq;
    while (o.seq == 0);
    o.answer = cores::MountState::Pending;
    o.sent = false;
    if (!o.path.assign(path)) {
        o.path.clear();
        o.sent = true;
        o.answered = o.seq;
        o.answer = cores::MountState::Failed;
        return;
    }
    (void)send_orders_();
}

cores::MountState DiskRelay::bind_answer(proto::DiskUnit unit) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    const infra::OptRef<Order> order = order_of_(unit);
    if (!order)
        return cores::MountState::Failed;
    const Order& o = *order;
    if (o.seq != 0 && o.answered != o.seq) {
        (void)send_orders_();
        if (!rt_.command_open) {
            if (Chan::Loan l = chan_.reap())
                land_(std::move(l), nullptr);
        }
    }
    return o.seq != 0 && o.answered == o.seq ? o.answer : cores::MountState::Pending;
}

bool DiskRelay::bound_read_only(proto::DiskUnit unit) const noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    const auto order = rt_.orders.find(unit);
    return order && order->read_only;
}

void DiskRelay::abandon_command() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    if (!rt_.command_open)
        return;
    rt_.stamp = rt_.stamp.next_epoch();
    close_command_();
    held_.reset();
    unplayed_.reset();
    image_.reset();
    rt_.abandoned.add();
}

void DiskRelay::abandon_command_on(proto::DiskUnit unit) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    if (rt_.open_unit.has_value() && *rt_.open_unit != unit)
        return;
    abandon_command();
}

void DiskRelay::order_notice(proto::DiskNotice kind) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    rt_.notices = rt_.notices.with_or_unchanged(kind);
    (void)send_orders_();
}

void DiskRelay::order_speed(proto::DriveSpeed speed) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    rt_.speed = speed;
    (void)send_orders_();
}

void DiskRelay::order_trays(proto::DiskUnits removable) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    rt_.trays = removable;
    (void)send_orders_();
}

bool DiskRelay::order_leaving() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    return order_keep_(proto::DiskNotice::Leaving, row_.keeps || rt_.turn_at.has_value());
}

bool DiskRelay::order_restarting() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    return order_keep_(proto::DiskNotice::Restarting, rt_.turn_at.has_value());
}

bool DiskRelay::order_keep_(proto::DiskNotice which, bool keeps) noexcept {
    if (!keeps || !rt_.attach.serves || !rt_.attach.lent)
        return false;
    rt_.leaving = Leaving::Asked;
    order_notice(which);
    return true;
}

void DiskRelay::attach(
    DiskAttachSeq order,
    infra::OptRef<cores::IDiskServant> servant,
    infra::OptRef<DiskWords> words
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    rt_.stamp = rt_.stamp.next_core();
    rt_.words = words;
    close_command_();
    held_.reset();
    unplayed_.reset();
    image_.reset();
    rt_.orders = {};
    rt_.notices = {};
    rt_.speed.reset();
    rt_.trays.reset();
    rt_.leaving = Leaving::No;
    rt_.owes = false;
    rt_.turn_at.reset();
    rt_.last_seen.reset();
    rt_.standing = proto::DiskAct::none();
    rt_.published.reset();
    while (Chan::Loan l = chan_.reap())
        land_(std::move(l), nullptr);
    Attachment& at = rt_.attach;
    at.servant = servant;
    at.serves = servant.has_value();
    at.ordered = order;
    at.owed = true;

    if (!servant && !at.lent) {
        at.owed = false;
        at.home = order;
        return;
    }
    (void)send_orders_();
}

void DiskRelay::bind_frames(infra::OptRef<proto::link::FrameRoute> frames) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    rt_.frames = frames;
}

bool DiskRelay::settle_attach(DiskAttachSeq order) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    if (rt_.attach.home.at_or_past(order))
        return true;

    while (!rt_.command_open) {
        Chan::Loan l = chan_.reap();
        if (!l)
            break;
        land_(std::move(l), nullptr);
    }
    (void)send_orders_();
    return rt_.attach.home.at_or_past(order);
}

void DiskRelay::close_command_() noexcept {
    rt_.command_open = false;
    rt_.open_unit.reset();
}

void DiskRelay::close_stale_command_(const RelayStamp& h) noexcept {
    if (!h.matches(rt_.stamp))
        return;
    close_command_();
    rt_.last_seen.reset();
}

void DiskRelay::owe_attach_again_(const Ask::Attach& a) noexcept {
    Attachment& at = rt_.attach;
    if (a.order != at.ordered)
        return;
    at.servant = a.servant;
    at.owed = true;
}

void DiskRelay::land_(Chan::Loan&& l, proto::link::Link* link) noexcept {
    if (!l.completed()) {
        rt_.stale.add();
        StaleLanding stale{*this};
        infra::dispatch<HeldLegs>(l->ask, stale);
        return;
    }

    if (l->ask.head.same_core(rt_.stamp)) {
        rt_.owes = l->owes;
        rt_.turn_at = l->turn_at;
    }
    infra::dispatch<infra::AllRouted>(l->ask, *this, l, link);
}

void DiskRelay::on(
    const Ask::Bind& a,
    const RelayStamp& h,
    Chan::Loan& l,
    proto::link::Link*
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    const infra::OptRef<Order> order = order_of_(a.unit);
    if (!h.same_core(rt_.stamp) || !order) {
        rt_.stale.add();
        return;
    }

    rt_.standing = l->act;
    Order& o = *order;
    if (a.seq != o.seq)
        return;
    o.answered = a.seq;
    o.answer = l->bound;
    o.read_only = l->read_only;
}

void DiskRelay::on(
    const Ask::Command&,
    const RelayStamp& h,
    Chan::Loan& l,
    proto::link::Link* link
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    act_(h, l, link);
}

void DiskRelay::on(
    const Ask::Resume&,
    const RelayStamp& h,
    Chan::Loan& l,
    proto::link::Link* link
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    act_(h, l, link);
}

void DiskRelay::on(
    const Ask::Attach& a,
    const RelayStamp&,
    Chan::Loan& l,
    proto::link::Link*
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    Attachment& at = rt_.attach;
    if (a.order == at.ordered)
        rt_.standing = l->act;
    if (a.order.at_or_past(at.home))
        at.home = a.order;
    if (!a.servant && a.order == at.sent)
        at.lent = false;
}

void DiskRelay::on(
    const Ask::Notice& a,
    const RelayStamp& h,
    Chan::Loan&,
    proto::link::Link*
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    const bool waited_for = a.which == proto::DiskNotice::Leaving
        || a.which == proto::DiskNotice::Restarting;
    if (waited_for && h.same_core(rt_.stamp))
        rt_.leaving = Leaving::Answered;
}

void DiskRelay::on(const Ask::Speed&, const RelayStamp&, Chan::Loan&, proto::link::Link*) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
}

void DiskRelay::on(const Ask::Trays&, const RelayStamp&, Chan::Loan&, proto::link::Link*) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
}

void DiskRelay::misrouted(const Ask&, Chan::Loan&, proto::link::Link*) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    rt_.stale.add();
}

void DiskRelay::act_(const RelayStamp& h, Chan::Loan& l, proto::link::Link* link) noexcept {
    if (!h.matches(rt_.stamp)) {
        rt_.stale.add();
        return;
    }
    const proto::DiskAct a = l->act;
    if (const std::optional<proto::DiskUnit> u = a.unit())
        rt_.open_unit = *u;
    if (a.kind() == proto::DiskAct::Kind::None) {
        close_command_();
        return;
    }

    if (!due_(a.not_before())) {
        rt_.waited.add();
        held_ = std::move(l);
        return;
    }
    if (a.kind() == proto::DiskAct::Kind::Hold) {
        resume_(std::move(l));
        return;
    }

    if (a.is_held()) {
        if (framing_fits_(a) && a.address()) {
            image_ = HeldImage{.slot = std::move(l)};
            return;
        }
        rt_.wire_faults.add();
        close_command_();
        return;
    }
    const bool behind = ring_plays_();
    if (behind && !joins_(a)) {
        held_ = std::move(l);
        return;
    }
    const Written written = behind ? write_lane_(LaneForm::AsGiven, a, l->bytes)
        : link == nullptr          ? Written::Faulted
                                   : write_(*link, a, l->bytes);
    switch (written) {
        case Written::Whole:
        case Written::Staged:
            break;
        case Written::Unsent:
            resume_(std::move(l));
            return;
        case Written::Dropped:
            rt_.dropped.add();
            close_command_();
            return;
        case Written::Faulted:
            rt_.wire_faults.add();
            close_command_();
            return;
    }
    rt_.acts.add();
    if (a.last()) {
        close_command_();
        return;
    }
    if (written == Written::Staged && a.confirms()) {
        unplayed_ = Unplayed{.slot = std::move(l), .frame = rt_.frames->ticket()};
        return;
    }
    resume_(std::move(l));
}

DiskRelay::Written DiskRelay::write_(
    proto::link::Link& link,
    const proto::DiskAct& a,
    std::span<std::byte> bytes
) noexcept {
    const bool block = a.kind() == proto::DiskAct::Kind::Out
        || a.kind() == proto::DiskAct::Kind::In;
    const proto::ReplyCount reads = block ? row_.status_reads : proto::ReplyCount{};

    if (!framing_fits_(a) || a.len() > bytes.size())
        return Written::Faulted;
    if (a.address() && reads != proto::ReplyCount{})
        return Written::Faulted;
    if (a.capture())
        return write_capture_(a);

    if (const std::optional<LaneForm> form = lane_form_(a))
        return write_lane_(*form, a, bytes);

    rt_.round_words.charge(a.words() + reads.link_words());
    const auto beat = link.command(row_.select, a.opcode());
    if (!beat)
        return Written::Faulted;
    if (const std::optional<proto::DiskAddress> address = a.address()) {
        const hal::LinkHalves at = address->halves();
        if (!link.word(at.low) || !link.word(at.high))
            return Written::Faulted;
    }
    for (proto::ReplyCount n{}; n < reads; n += proto::ReplyCount{1}) {
        if (!link.read())
            return Written::Faulted;
    }

    if (const std::optional<proto::DiskStatusTag> tag = a.tag(); tag && !tag->holds(*beat)) {
        link.close();
        return Written::Dropped;
    }
    switch (a.kind()) {
        case proto::DiskAct::Kind::Out:
            for (ActWords words{bytes.first(a.len()), a.framing()}; words.left();) {
                if (!link.word(words.next()))
                    return Written::Faulted;
            }
            break;
        case proto::DiskAct::Kind::In:
            if (!read_words(bytes.first(a.len()), a.framing(), [&link] { return link.read(); }))
                return Written::Faulted;
            break;
        case proto::DiskAct::Kind::Signal: {
            const std::optional<hal::LinkWord> w = a.word();
            if (w.has_value() && !link.word(*w))
                return Written::Faulted;
            break;
        }
        case proto::DiskAct::Kind::None:
        case proto::DiskAct::Kind::Hold:
            break;
    }
    link.close();
    return Written::Whole;
}

bool DiskRelay::play_piece_(hal::ISpiTransport& port, HeldImage& image) const noexcept {
    const proto::DiskAct a = image.slot->act;
    if (image.moved.empty()) {
        port.select(proto::link::chip_select(row_.select));
        const hal::LinkHalves at = a.address().value_or(proto::DiskAddress{}).halves();
        for (const hal::LinkWord word : {a.opcode(), at.low, at.high})
            if (!port.transfer(word))
                return false;
    }
    const std::span<std::byte> image_bytes = std::span{image.slot->bytes}.first(a.len());
    const std::span<std::byte> piece = kImagePieceWords.byte_count_at(a.framing())
                                           .first_in(image.moved.past_in(image_bytes));
    image.moved += infra::ByteCount{piece.size()};
    if (a.kind() == proto::DiskAct::Kind::In)
        return read_words(piece, a.framing(), [&port] { return port.transfer(hal::LinkWord{}); });
    for (ActWords words{piece, a.framing()}; words.left();)
        if (!port.transfer(words.next()))
            return false;
    return true;
}

void DiskRelay::play_image(hal::ISpiTransport& port) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    if (!image_)
        return;
    const bool played = play_piece_(port, *image_);
    if (played && image_->moved < infra::ByteCount{image_->slot->act.len()})
        return;
    port.deselect();
    Chan::Loan l = std::move(image_->slot);
    image_.reset();
    if (!played) {
        rt_.wire_faults.add();
        close_command_();
        return;
    }
    rt_.acts.add();
    if (l->act.last()) {
        close_command_();
        return;
    }
    resume_(std::move(l));
}

void DiskRelay::restart_image() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, A);
    if (image_)
        image_->moved = {};
}

bool DiskRelay::lane_open_(const proto::DiskLaneAct& lane) const noexcept {
    proto::LaneNeeds left = lane.needs;
    while (const std::optional<proto::LaneNeed> need = left.pop_lowest())
        if (shows_(*need, lane.select))
            return true;
    return false;
}

bool DiskRelay::shows_(proto::LaneNeed need, proto::LinkSel select) const noexcept {
    switch (need) {
        case proto::LaneNeed::RequestWord:
            return word_(proto::WordUse::DiskRequest).has_value();
        case proto::LaneNeed::LongFrame:
            return rt_.frames->takes(select, kMaxFrameWords);
        case proto::LaneNeed::IdeFrames:
            return rt_.frames->ide_frames()
                && rt_.frames->takes(select, proto::DiskAct::max_words());
        case proto::LaneNeed::kCount:
            break;
    }
    return false;
}

std::optional<DiskRelay::LaneForm> DiskRelay::lane_form_(const proto::DiskAct& a) const noexcept {
    if (!row_.lane || !rt_.frames || !rt_.frames->off_link())
        return std::nullopt;
    const proto::DiskLaneAct& lane = *row_.lane;
    if (!lane_open_(lane))
        return std::nullopt;
    if (lane.opcode) {
        const bool piece = a.packed_block_out() && !a.address();
        if (!piece || !rt_.frames->takes(lane.select, kPieceHeadWords + a.data_words()))
            return std::nullopt;
        return LaneForm::Piece;
    }
    if (!a.write_only(row_.status_reads) || !rt_.frames->takes(lane.select, a.words()))
        return std::nullopt;
    return LaneForm::AsGiven;
}

bool DiskRelay::joins_(const proto::DiskAct& a) const noexcept {
    return a.follows()
        && framing_fits_(a)
        && lane_form_(a) == LaneForm::AsGiven
        && rt_.frames->has_room(row_.lane->select, a.words());
}

DiskRelay::Written DiskRelay::write_lane_(
    LaneForm form,
    const proto::DiskAct& a,
    std::span<const std::byte> bytes
) noexcept {
    const proto::DiskLaneAct& lane = *row_.lane;
    const infra::OptRef<proto::ILinkFrame> lent = rt_.frames->lane();
    if (!lent)
        return Written::Faulted;
    proto::ILinkFrame& frame = *lent;
    const os::RawMonotonicClock::time_point begun = clock_.now();
    switch (form) {
        case LaneForm::Piece: {
            const infra::OptRef<RtWord> request = word_(proto::WordUse::DiskRequest);
            const std::optional<hal::RegWord> asked = request ? request->read() : std::nullopt;
            if (!asked || !lane.opcode)
                return Written::Faulted;
            const hal::LinkWord status = asked->halves().low;
            if (const std::optional<proto::DiskStatusTag> tag = a.tag(); tag && !tag->holds(status))
                return Written::Dropped;
            if (!frame.begin(lane.select, *lane.opcode) || !frame.word(status))
                return Written::Faulted;
            break;
        }
        case LaneForm::AsGiven: {
            if (!frame.begin(lane.select, a.opcode()))
                return Written::Faulted;
            if (const std::optional<proto::DiskAddress> address = a.address()) {
                const hal::LinkHalves at = address->halves();
                if (!frame.word(at.low) || !frame.word(at.high))
                    return Written::Faulted;
            }
            break;
        }
    }
    for (ActWords words{bytes.first(a.len()), a.framing()}; words.left();) {
        if (!frame.word(words.next()))
            return Written::Faulted;
    }
    if (!frame.end())
        return Written::Faulted;
    published_(begun);
    return Written::Staged;
}

void DiskRelay::published_(os::RawMonotonicClock::time_point begun) noexcept {
    const os::RawMonotonicClock::time_point at = clock_.now();
    rt_.lane_write.add(at - begun);
    rt_.published = Published{.frame = rt_.frames->ticket(), .at = at};
    rt_.lane_acts.add();
}

DiskRelay::Written DiskRelay::write_capture_(const proto::DiskAct& a) noexcept {
    if (!row_.captures() || !rt_.frames || !rt_.frames->captures() || !lane_open_(*row_.lane))
        return Written::Unsent;
    const proto::LinkSel select = row_.lane->select;
    const std::optional<proto::link::CaptureFrame> frame = proto::link::CaptureFrame::of(a, select);
    if (!frame || !rt_.frames->takes(select, frame->words()))
        return Written::Unsent;
    const os::RawMonotonicClock::time_point begun = clock_.now();
    if (!rt_.frames->capture(*frame))
        return Written::Unsent;
    published_(begun);
    return Written::Staged;
}

bool DiskRelay::due_(proto::DiskAct::NotBefore at) const noexcept {
    if (at == proto::DiskAct::NotBefore{})
        return true;
    return clock_.now() >= at;
}

bool DiskRelay::framing_fits_(const proto::DiskAct& a) const noexcept {
    const infra::ByteCount most{row_.wide ? proto::kDiskFrameBytes : proto::kDiskActBytes};
    if (a.is_held()) {
        const bool whole = a.framing() == hal::Width::Byte || (a.len() & 1u) == 0u;
        return row_.wide && whole && a.len() != 0 && a.len() <= proto::kDiskSlotBytes;
    }
    if (a.framing() == hal::Width::Byte) {
        return row_.wide && a.len() <= proto::kDiskFrameBytes / proto::DiskAct::kWordBytes;
    }
    return (a.len() & 1u) == 0u
        && infra::ByteCount{a.len()} <= (a.capture() ? proto::kDiskCaptureBytes : most);
}

void DiskRelay::write_standing_(proto::link::Link& link) noexcept {
    if (rt_.standing.kind() != proto::DiskAct::Kind::Signal)
        return;
    const infra::OptRef<RtWord> standing = word_(proto::WordUse::DiskStanding);
    if (standing && !rt_.standing.word()) {
        const hal::RegWord stored = hal::RegWord::of(
            hal::LinkHalves{.low = rt_.standing.opcode(), .high = {}}
        );
        if (!standing->write(stored))
            rt_.wire_faults.add();
        return;
    }
    if (write_(link, rt_.standing, {}) != Written::Whole)
        rt_.wire_faults.add();
}

infra::OptRef<RtWord> DiskRelay::word_(proto::WordUse use) const noexcept {
    if (!rt_.words)
        return {};
    return rt_.words->held(use);
}

bool DiskRelay::send_attach_() noexcept {
    Attachment& at = rt_.attach;
    if (!at.owed)
        return true;
    Chan::Loan l = chan_.acquire();
    if (!l)
        return false;
    l->ask = ask_of(
        Ask::Attach{.servant = std::exchange(at.servant, {}), .order = at.ordered},
        rt_.stamp
    );
    l->act = {};
    chan_.send(std::move(l));
    at.owed = false;
    at.sent = at.ordered;
    if (at.serves)
        at.lent = true;
    return true;
}

bool DiskRelay::send_orders_() noexcept {
    if (!send_attach_() || !send_trays_())
        return false;
    proto::DiskUnits units = row_.units;
    while (const std::optional<proto::DiskUnit> unit = units.pop_lowest()) {
        if (!send_order_(*unit))
            return false;
    }
    return send_speed_() && send_notices_();
}

bool DiskRelay::send_speed_() noexcept {
    if (!rt_.speed)
        return true;
    Chan::Loan l = chan_.acquire();
    if (!l)
        return false;
    l->ask = ask_of(Ask::Speed{.speed = *rt_.speed}, rt_.stamp);
    l->act = {};
    chan_.send(std::move(l));
    rt_.speed.reset();
    return true;
}

bool DiskRelay::send_trays_() noexcept {
    if (!rt_.trays)
        return true;
    Chan::Loan l = rt_.command_open ? Chan::Loan{} : chan_.acquire();
    if (!l)
        return false;
    l->ask = ask_of(Ask::Trays{.removable = *rt_.trays}, rt_.stamp);
    l->act = {};
    chan_.send(std::move(l));
    rt_.trays.reset();
    return true;
}

bool DiskRelay::send_notices_() noexcept {
    proto::DiskNotices owed = rt_.notices;
    while (const std::optional<proto::DiskNotice> kind = owed.pop_lowest()) {
        Chan::Loan l = chan_.acquire();
        if (!l)
            return false;
        l->ask = ask_of(Ask::Notice{.which = *kind}, rt_.stamp);
        l->act = {};
        chan_.send(std::move(l));
        rt_.notices = rt_.notices.without(*kind);
    }
    return true;
}

bool DiskRelay::send_order_(proto::DiskUnit unit) noexcept {
    Order& o = rt_.orders[unit];
    if (o.seq == 0 || o.sent)
        return true;
    Chan::Loan l = rt_.command_open ? Chan::Loan{} : chan_.acquire();
    if (!l)
        return false;
    Ask::Bind b{.unit = unit, .seq = o.seq};
    (void)b.path.assign(o.path.view());
    l->ask = ask_of(b, rt_.stamp);
    l->act = {};
    l->bound = cores::MountState::Pending;
    l->read_only = false;
    chan_.send(std::move(l));
    o.sent = true;
    return true;
}

bool DiskRelay::poll_(proto::link::Link& link, const proto::DiskPollProgram& poll) noexcept {
    using Outcome = proto::link::PollFrameRead::Outcome;
    const std::span<const proto::DiskPollStep> steps = form_(poll);
    const proto::DiskPollStep& asking = steps.front();
    const proto::user_io::PollFrameShape& head = asking.frame;
    proto::link::PollFrameRead first = read_step_(link, asking, rt_.last_seen);

    if (asking.reads_twice && first.outcome == Outcome::Taken)
        first = read_step_(link, asking, rt_.last_seen);
    if (first.outcome == Outcome::Faulted) {
        rt_.wire_faults.add();
        return false;
    }
    rt_.polls.add();

    if (first.outcome == Outcome::Held && !turn_due_())
        return true;
    Ask::Command c{.block = first.frame};
    const proto::ReplyWord asked = head.guard_word(first.frame);

    Chan::Loan l;
    for (const proto::DiskPollStep& step : steps.subspan(1)) {
        if (!step.pops || !asked.intersects(step.gate))
            continue;
        l = chan_.acquire();
        if (!l) {
            rt_.declines.add();
            return true;
        }
        break;
    }
    bool popped = false;
    const proto::DiskStepIndex end = infra::affine::end_of<proto::DiskStepIndex>(
        proto::DiskStepCount::of(steps)
    );
    for (proto::DiskStepIndex i = proto::kHeadStep.next(); i < end; i = i.next()) {
        const proto::DiskPollStep& step = infra::at_index(steps, i);
        if (!runs_(steps, i, asked)) {

            const proto::DiskStepIndex behind = i.next();
            const bool gives_way = behind < end
                && infra::at_index(steps, behind).alternate
                && runs_(steps, behind, asked);
            if (!step.alternate && !gives_way)
                c.block.keep_blank(step.frame.kept());
            continue;
        }
        const proto::link::PollFrameRead more = read_step_(link, step, std::nullopt);
        if (more.outcome == Outcome::Faulted) {
            rt_.wire_faults.add();
            if (!popped)
                return false;
            break;
        }
        keep_window_(c.block, step, more.frame);
        if (step.alternate && step.repeats == proto::ReplyCount{}) {
            c.block.keep_blank(
                infra::affine::saturating_sub(
                    infra::at_index(steps, i.prior()).frame.kept(),
                    step.frame.kept()
                )
            );
        }
        popped = popped || step.pops;
        const proto::ReplyCount again = proto::DiskPollProgram::windows_after_first(steps, i);
        bool faulted = false;
        for (proto::ReplyCount n{}; n < again && !faulted; n += proto::ReplyCount{1}) {
            const proto::link::PollFrameRead status = read_step_(link, steps.front(), std::nullopt);
            if (status.outcome == Outcome::Faulted) {
                faulted = true;
                break;
            }
            if (!head.guard_word(status.frame).intersects(step.gate))
                break;
            const proto::link::PollFrameRead window = read_step_(link, step, std::nullopt);
            if (window.outcome == Outcome::Faulted) {
                faulted = true;
                break;
            }
            keep_window_(c.block, step, window.frame);
        }
        if (faulted) {
            rt_.wire_faults.add();
            if (!popped)
                return false;
            break;
        }
    }
    if (!l)
        l = chan_.acquire();
    if (!l) {
        rt_.declines.add();
        return true;
    }
    l->ask = ask_of(c, rt_.stamp);
    l->act = {};
    chan_.send(std::move(l));
    rt_.command_open = true;
    rt_.last_seen = asked;
    rt_.lent.add();
    return true;
}

std::span<const proto::DiskPollStep> DiskRelay::form_(
    const proto::DiskPollProgram& poll
) const noexcept {
    const std::span<const proto::DiskPollStep> words = poll.words_form();
    if (words.empty())
        return poll.steps();
    for (const proto::DiskPollStep& step : words) {
        if (!step.word)
            continue;
        const infra::OptRef<RtWord> held = step.word->protocol == row_.protocol
            ? word_(step.word->use)
            : infra::OptRef<RtWord>{};
        if (!held || held->dir() != proto::WordDir::Read)
            return poll.steps();
    }
    return words;
}

proto::link::PollFrameRead DiskRelay::read_step_(
    proto::link::Link& link,
    const proto::DiskPollStep& step,
    std::optional<proto::ReplyWord> last_seen
) noexcept {
    using Outcome = proto::link::PollFrameRead::Outcome;
    if (!step.word) {
        const proto::link::PollFrameRead read = link.read_poll_frame(step.frame, last_seen);
        rt_.round_words.charge(read.charged);
        return read;
    }
    proto::link::PollFrameRead out{};
    const infra::OptRef<RtWord> held = word_(step.word->use);
    const std::optional<hal::RegWord> got = held ? held->read() : std::nullopt;
    if (!got)
        return out;
    const hal::LinkHalves halves = got->halves();
    out.frame.keep(halves.low);
    if (step.frame.kept() == proto::kWordStepReplies)
        out.frame.keep(halves.high);
    out.outcome = step.frame.guard_holds(out.frame, last_seen) ? Outcome::Taken : Outcome::Held;
    return out;
}

bool DiskRelay::runs_(
    std::span<const proto::DiskPollStep> steps,
    proto::DiskStepIndex at,
    proto::ReplyWord asked
) noexcept {
    const proto::DiskPollStep& step = infra::at_index(steps, at);
    if (!asked.intersects(step.gate))
        return false;
    return !step.alternate || !asked.intersects(infra::at_index(steps, at.prior()).gate);
}

void DiskRelay::keep_window_(
    proto::user_io::PollFrame& block,
    const proto::DiskPollStep& step,
    const proto::user_io::PollFrame& window
) noexcept {
    block.keep_all(window);
    for (proto::ReplyCount n = window.kept; n < step.frame.kept(); n += proto::ReplyCount{1})
        block.keep_blank(proto::ReplyCount{1});
}

void DiskRelay::serve() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    while (serve_one_()) {
    }
    if (!io_.servant)
        return;
    if (const std::optional<cores::DriveTally> did = io_.servant->tally())
        drive_tally_.publish(*did);
    if (const infra::OptRef<const proto::link::CaptureTally> came = io_.servant->capture_tally())
        capture_tally_.publish(*came);
    const cores::ServantNotice notice = io_.servant->take_notice();
    if (notice == cores::ServantNotice::None)
        return;
    notice_record_.notice = notice;
    notice_record_.count.add();
    notices_.publish(notice_record_);
}

bool DiskRelay::serve_one_() noexcept {
    bool kicks = false;
    {
        Job job = chan_.take();
        if (!job)
            return false;
        infra::dispatch<infra::AllRouted>(job->ask, *this, job);
        job->owes = io_.servant.has_value() && io_.servant->owes_leaving();
        job->turn_at = io_.servant ? io_.servant->next_turn() : std::nullopt;
        kicks = buys_round_(*job);
        job.complete();
    }
    if (kicks && rt_kick_)
        (void)rt_kick_->kick_once();
    return true;
}

bool DiskRelay::buys_round_(const DiskSlot& answered) const noexcept {
    const Ask::Kind asked = infra::kind_of(answered.ask);
    if (!serves_(answered.ask.head))
        return false;
    if (answered.act.not_before() != proto::DiskAct::NotBefore{})
        return false;
    if (asked == Ask::Kind::Resume)
        return true;
    return asked == Ask::Kind::Command && answered.act.kind() != proto::DiskAct::Kind::None;
}

bool DiskRelay::serves_(const RelayStamp& h) const noexcept {
    return io_.servant.has_value() && h.same_core(io_.served);
}

void DiskRelay::on(const Ask::Bind& a, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    job->bound = serves_(h) ? io_.servant->bind(a.unit, a.path.view()) : cores::MountState::Failed;
    job->read_only = serves_(h) && io_.servant->read_only(a.unit);
    job->act = serves_(h) ? io_.servant->standing() : proto::DiskAct::none();
}

void DiskRelay::on(const Ask::Command& a, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    job->act = serves_(h) ? io_.servant->start_wide(a.block, job->bytes) : proto::DiskAct::none();
}

void DiskRelay::on(const Ask::Resume&, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    job->act = serves_(h) ? io_.servant->resume_wide(job->bytes) : proto::DiskAct::none();
}

void DiskRelay::on(const Ask::Notice& a, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    if (serves_(h))
        io_.servant->notice(a.which);
    job->act = proto::DiskAct::none();
}

void DiskRelay::on(const Ask::Speed& a, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    if (serves_(h))
        io_.servant->set_speed(a.speed);
    job->act = proto::DiskAct::none();
}

void DiskRelay::on(const Ask::Trays& a, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    if (serves_(h))
        io_.servant->set_trays(a.removable);
    job->act = proto::DiskAct::none();
}

void DiskRelay::on(const Ask::Attach& a, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    if (io_.servant)
        io_.servant->release();
    io_.servant = a.servant;
    io_.served = h;
    drive_tally_.publish(cores::DriveTally{});
    capture_tally_.publish(proto::link::CaptureTally{});
    job->act = io_.servant ? io_.servant->standing() : proto::DiskAct::none();
}

void DiskRelay::misrouted(const Ask&, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DiskRelay, B);
    job->act = proto::DiskAct::none();
}

}
