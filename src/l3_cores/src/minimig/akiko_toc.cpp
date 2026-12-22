// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/akiko_toc.h"

#include <algorithm>

#include "cores/minimig/akiko_subcode.h"
#include "infra/span_cut.h"

namespace mister::cores::minimig::akiko {

namespace {

using svc::disc::QChannel;
using svc::disc::QControl;
using svc::disc::QTimes;
using svc::disc::TocPoint;

constexpr svc::TrackCount kMaxTracks{99};

constexpr svc::TrackCount kMinRows{2};

QControl control_of(const Track& t) noexcept {
    return CdDisc::q_control(t);
}

QChannel point_row(TocPoint point, QControl control, svc::Msf at) noexcept {
    return QChannel::lead_in(control, point, QTimes{svc::Msf{}, at});
}

QChannel track_row(const Track& t) noexcept {
    return QChannel::lead_in(
        control_of(t),
        TocPoint::of_track(t.number),
        QTimes{svc::Msf{}, svc::Msf::of_lba_bcd_masked(t.start + svc::disc::kRedBookPregap)}
    );
}

}

void AkikoToc::clear() noexcept {
    TASTY_SEAT_BODY(AkikoToc);
    count_ = PointCount{};
    push_.reset();
}

void AkikoToc::add_(svc::disc::QChannel row) noexcept {
    if (count_ >= kPointLimit)
        return;
    infra::at_index(table_, infra::affine::end_of<PointIndex>(count_)) = row;
    count_ += PointCount{1};
}

void AkikoToc::build(std::span<const Track> rows) noexcept {
    TASTY_SEAT_BODY(AkikoToc);
    clear();
    const svc::TrackCount rows_count = svc::TrackCount::truncating(rows.size());
    if (rows_count < kMinRows)
        return;
    const svc::TrackCount real = infra::affine::saturating_sub(rows_count, svc::TrackCount{1});
    if (real > kMaxTracks)
        return;
    const QControl first = control_of(rows.front());

    add_(point_row(
        TocPoint::first_track_info(),
        first,
        svc::Msf{svc::TrackNumber{1}.bcd_byte(), 0, 0}
    ));
    add_(point_row(TocPoint::last_track_info(), first, svc::Msf{real.bcd_byte(), 0, 0}));
    add_(point_row(
        TocPoint::lead_out(),
        first,
        svc::Msf::of_lba_bcd_masked(
            infra::at_index(rows, real.next_index()).start + svc::disc::kRedBookPregap
        )
    ));
    for (svc::TrackIndex i{}; real.contains(i); i += svc::TrackCount{1})
        add_(track_row(infra::at_index(rows, i)));
}

std::optional<SubqReply> AkikoToc::next() noexcept {
    TASTY_SEAT_BODY(AkikoToc);
    if (!push_)
        return std::nullopt;
    if (count_ == PointCount{}) {
        push_.reset();
        return SubqReply::no_toc();
    }
    const PointCount tracks = infra::affine::saturating_sub(count_, kLeadInPoints);
    const PointIndex turn = push_->point();
    const PointIndex at = infra::affine::in_bounds(tracks, turn)
        ? turn + kLeadInPoints
        : PointIndex{} + (turn - infra::affine::end_of<PointIndex>(tracks));
    const SubqReply out = SubqReply::drip(
        infra::at_index(table_, at).with_relative(push_->lead_in_time())
    );
    const DripStep next = push_->next();
    push_ = infra::affine::in_bounds(count_, next.point()) ? std::optional{next} : std::nullopt;
    return out;
}

namespace {

constexpr infra::ByteOffset kQChannelAt{12};

}

QChannel q_position(std::span<const Track> rows, proto::Lba lba) noexcept {
    const svc::Msf absolute = svc::Msf::of_lba_bcd_masked(lba + svc::disc::kRedBookPregap);
    const auto times = [absolute](proto::BlockCount relative) {
        return QTimes{svc::Msf::of_lba_bcd_masked(proto::Lba{} + relative), absolute};
    };
    const std::optional<svc::TrackIndex> in = CdDisc::track_at(rows, lba, CdDisc::Gap::Own);
    if (in) {
        const Track& t = infra::at_index(rows, *in);
        return QChannel::of_track(control_of(t), t.number, times(lba - t.start));
    }
    if (const std::optional<svc::TrackIndex> next = CdDisc::track_ahead(rows, lba)) {
        const Track& t = infra::at_index(rows, *next);
        return QChannel::of_pregap(control_of(t), t.number, times(t.start - lba));
    }

    const Track& last = infra::at_index(rows, CdDisc::real_tracks(rows).last_index());
    return QChannel::of_track(control_of(last), last.number, times(lba - last.start));
}

Subcode subcode_channels(std::span<const Track> rows, proto::Lba lba) noexcept {
    Subcode out{};
    if (CdDisc::real_tracks(rows).empty())
        return out;
    const QChannel row = q_position(rows, lba);
    const std::span<std::byte> q = infra::affine::from(std::span(out), kQChannelAt);
    row.store(q.first<QChannel::kBytes>());
    std::ranges::copy(row.crc(), q.subspan<QChannel::kBytes>().begin());
    return out;
}

}
