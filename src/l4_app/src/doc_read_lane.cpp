// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/doc_read_lane.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>

#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "svc/file.h"
#include "svc/vfs.h"

namespace mister::app {

DocReadLane::DocReadLane(const svc::Vfs& vfs) noexcept
    : vfs_(vfs),
      chan_(xthread::Polled{}, xthread::Polled{}) {}

DocReadLane::DocReadLane(const svc::Vfs& vfs, xthread::WakeFlag& io_wake) noexcept
    : vfs_(vfs),
      chan_(io_wake, xthread::Polled{}) {}

DocReadLane::Ticket DocReadLane::mint_() noexcept {
    ui_.last = ui_.last.next();
    return ui_.last;
}

void DocReadLane::reap_() noexcept {
    while (Chan::Loan done = chan_.reap()) {
        const auto lost = std::ranges::find(ui_.forgotten, done->ticket);
        if (lost != ui_.forgotten.end()) {
            *lost = Ticket{};
            continue;
        }
        const auto free = std::ranges::find_if(ui_.held, [](const Chan::Loan& h) { return !h; });
        if (free != ui_.held.end())
            *free = std::move(done);
    }
}

Ex<DocReadLane::Ticket> DocReadLane::ask(std::string_view rel, proto::FileOffset from) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DocReadLane, A);
    if (rel.empty()) {
        ui_.refusals.add();
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    reap_();
    Chan::Loan loan = chan_.acquire();
    if (!loan) {
        ui_.refusals.add();
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    if (!loan->rel.assign(rel)) {
        ui_.refusals.add();
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    const Ticket ticket = mint_();
    loan->from = from;
    loan->ticket = ticket;
    loan->length = proto::FileSize{};
    loan->ends = false;
    loan->fault.reset();
    chan_.send(std::move(loan));
    return ticket;
}

std::optional<DocReadLane::Answer> DocReadLane::take(
    Ticket ticket,
    std::span<std::byte> into
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DocReadLane, A);
    if (!ticket.issued())
        return std::nullopt;
    reap_();
    for (Chan::Loan& home : ui_.held) {
        if (!home || home->ticket != ticket)
            continue;
        const std::span<const std::byte> read = infra::affine::first_clamped(
            std::span<const std::byte>{home->data},
            home->length
        );
        const std::size_t copied = std::min(read.size(), into.size());
        if (copied != 0)
            std::memcpy(into.data(), read.data(), copied);
        Answer answer{
            .from = home->from,
            .length = proto::FileSize::of(read.first(copied)),
            .ends = home->ends,
            .fault = home->fault
        };

        if (!home.completed())
            answer.fault = Error{Errc::cancelled, ERR_SITE(), 0};
        home = Chan::Loan{};
        return answer;
    }
    return std::nullopt;
}

void DocReadLane::forget(Ticket ticket) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DocReadLane, A);
    if (!ticket.issued())
        return;
    reap_();
    for (Chan::Loan& home : ui_.held) {
        if (home && home->ticket == ticket) {
            home = Chan::Loan{};
            return;
        }
    }
    const auto free = std::ranges::find(ui_.forgotten, Ticket{});
    if (free != ui_.forgotten.end())
        *free = ticket;
}

void DocReadLane::serve() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(DocReadLane, B);
    Chan::Job job = chan_.take();
    if (!job)
        return;
    job->length = proto::FileSize{};
    job->ends = false;
    job->fault.reset();
    const auto file = vfs_.open(job->rel.view(), svc::OpenMode::Read);
    if (!file) {
        job->fault = file.error();
        job.complete();
        return;
    }
    const auto read = (*file)->read_at(job->from, std::span<std::byte>{job->data});
    if (!read) {
        job->fault = read.error();
        job.complete();
        return;
    }
    job->length = proto::FileSize::of(*read);
    const auto size = (*file)->size();
    if (!size) {
        job->fault = size.error();
    } else {
        job->ends = !size->holds(job->from + job->length);
    }
    job.complete();
}

bool DocReadLane::idle() const noexcept {
    return chan_.outbound() == 0;
}

}
