// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/save_backup_job.h"

#include <algorithm>
#include <cerrno>
#include <utility>

#include "infra/errno.h"
#include "infra/error.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "svc/card_writer.h"
#include "svc/slot_path.h"
#include "svc/vfs.h"
#include "no_space.h"

namespace mister::svc {

namespace {

std::optional<SlotPathText> name_of(std::string_view save, SaveCopyNo no) noexcept {
    SlotPathText t{};
    if (!t.assign(save))
        return std::nullopt;
    if (no.is_save())
        return t;
    if (!t.append(SaveBackupJob::kSuffix))
        return std::nullopt;
    if (no != kNewestSaveCopy && !t.append(no.digit()))
        return std::nullopt;
    return t;
}

std::optional<SlotPathText> spare_of(std::string_view save) noexcept {
    SlotPathText t{};
    const std::string_view dir = infra::dir_prefix(save);
    const bool fits = t.assign(dir)
        && t.append(SaveBackupJob::kSpareHead)
        && t.append(save.substr(dir.size()))
        && t.append(SaveBackupJob::kSpareTail);
    return fits ? std::optional{t} : std::nullopt;
}

enum class Place : std::uint8_t { Free, Held, NoName, Refused };

Place look_at(const Vfs& card, std::string_view save, SaveCopyNo no) {
    const std::optional<SlotPathText> name = name_of(save, no);
    if (!name)
        return Place::NoName;
    const StorageProbe::NameKind kind = card.probe().name_kind(name->view());
    const auto f = card.open(name->view(), OpenMode::Read);
    if (!f) {
        const Error& e = f.error();
        if (e.code == Errc::os && e.os_errno() == infra::Errno{ENAMETOOLONG})
            return Place::NoName;
        const bool absent = e.code == Errc::not_found && kind == StorageProbe::NameKind::Absent;
        return absent ? Place::Free : Place::Refused;
    }
    if (kind != StorageProbe::NameKind::PlainFile)
        return Place::Refused;
    const auto size = (*f)->size();
    if (!size)
        return Place::Refused;
    return size->empty() ? Place::Free : Place::Held;
}

}

SaveBackupJob::Outcome SaveBackupJob::step(const Desk& d, CardWriter& writer) noexcept {
    TASTY_SEAT_BODY(SaveBackupJob);
    switch (step_) {
        case Step::Survey:
            return survey_(d);
        case Step::Match:
            return match_(d);
        case Step::Weigh:
            return weigh_(d);
        case Step::Reuse:
            return reuse_(d, writer);
        case Step::Copy:
            return copy_(d, writer);
        case Step::Move:
            return move_(d, writer);
        case Step::Clear:
            return clear_(d, writer);
    }
    return Outcome::Skipped;
}

void SaveBackupJob::take_room_(SaveCopyNo no) noexcept {
    room_ = no;
    step_ = Step::Copy;
}

SaveBackupJob::Outcome SaveBackupJob::survey_(const Desk& d) {
    switch (look_at(d.card, d.save, at_)) {
        case Place::Refused:
            return Outcome::Skipped;
        case Place::NoName:
            if (at_ == kNewestSaveCopy)
                return Outcome::Skipped;
            last_ = at_.newer();
            only_repeats_ = true;
            break;
        case Place::Free:
            room_free_ = true;
            take_room_(at_);
            if (at_ == kNewestSaveCopy)
                return Outcome::Working;
            break;
        case Place::Held:
            if (at_ == last_)
                break;
            at_ = at_.older();
            return Outcome::Working;
    }
    step_ = Step::Match;
    return Outcome::Working;
}

SaveBackupJob::Outcome SaveBackupJob::match_(const Desk& d) {
    if (!pair_ && !open_pair_(d, kNewestSaveCopy))
        return Outcome::Skipped;
    if (pair_->older_size == pair_->newer_size) {
        const std::optional<Stretch> s = read_pair_(d);
        if (s && std::ranges::equal(s->older, s->newer))
            return pair_->over() ? Outcome::Kept : Outcome::Working;
    }
    pair_.reset();
    if (room_) {
        take_room_(*room_);
    } else if (last_ == kNewestSaveCopy && !only_repeats_) {
        take_room_(kNewestSaveCopy);
    } else {
        at_ = last_;
        step_ = Step::Weigh;
    }
    return Outcome::Working;
}

SaveBackupJob::Outcome SaveBackupJob::weigh_(const Desk& d) {
    if (!pair_ && !open_pair_(d, at_))
        return Outcome::Skipped;
    const std::optional<Stretch> s = read_pair_(d);
    if (s) {
        pair_->overlap.feed(s->older, s->newer);
        if (!pair_->over())
            return Outcome::Working;
    }

    const bool repeated = !s || !pair_->overlap.mostly_gone();

    const bool goes = repeated && (!full_ || pair_->older_size >= size_);
    pair_.reset();
    if (goes) {
        take_room_(at_);
        if (full_)
            step_ = Step::Reuse;
    } else if (at_ != kNewestSaveCopy) {
        at_ = at_.newer();
    } else if (only_repeats_) {
        return Outcome::Skipped;
    } else {
        take_room_(last_);
    }
    return Outcome::Working;
}

SaveBackupJob::Outcome SaveBackupJob::reuse_(const Desk& d, CardWriter& writer) {
    const std::optional<SlotPathText> gone = name_of(d.save, *room_);
    if (!gone || !writer.replace({gone->view(), d.temp}))
        return Outcome::Skipped;
    room_free_ = true;
    step_ = Step::Copy;
    return Outcome::Working;
}

SaveBackupJob::Outcome SaveBackupJob::copy_refused_(const Error& e) noexcept {
    if (full_ || !detail::no_space(e))
        return Outcome::Skipped;
    from_.reset();
    to_.reset();
    full_ = true;
    only_repeats_ = true;
    if (room_free_) {
        if (*room_ == kNewestSaveCopy)
            return Outcome::Skipped;
        last_ = room_->newer();
        room_free_ = false;
    }
    at_ = last_;
    step_ = Step::Weigh;
    return Outcome::Working;
}

SaveBackupJob::Outcome SaveBackupJob::copy_(const Desk& d, CardWriter& writer) {
    if (!from_) {
        auto from = d.card.open(d.save, OpenMode::Read);
        if (!from)
            return Outcome::Skipped;
        const auto size = (*from)->size();
        if (!size)
            return Outcome::Skipped;
        if (size->empty())
            return Outcome::Kept;
        size_ = *size;
        auto to = writer.open(d.temp, OpenMode::Truncate);
        if (!to)
            return copy_refused_(to.error());
        from_ = std::move(*from);
        to_ = std::move(*to);
        cursor_ = proto::kFileStart;
    }
    const FileSize n = ((proto::kFileStart + size_) - cursor_).min(proto::kCommitChunkBytes);
    const std::span<std::byte> chunk = infra::affine::first(d.chunk, n);
    if (!from_->read_exact_at(cursor_, chunk))
        return Outcome::Skipped;
    if (const auto w = to_->write_all_at(cursor_, chunk); !w)
        return copy_refused_(w.error());
    if (const auto f = to_->flush(); !f)
        return copy_refused_(f.error());
    cursor_ += n;
    if (cursor_ < proto::kFileStart + size_)
        return Outcome::Working;
    from_.reset();
    to_.reset();
    at_ = *room_;
    step_ = Step::Move;
    return Outcome::Working;
}

SaveBackupJob::Outcome SaveBackupJob::move_(const Desk& d, CardWriter& writer) {
    const std::optional<SlotPathText> into = name_of(d.save, at_);
    if (!into)
        return Outcome::Skipped;
    if (at_ != kNewestSaveCopy) {
        if (!room_free_) {
            const std::optional<SlotPathText> spare = spare_of(d.save);
            if (!spare || !writer.replace({into->view(), spare->view()}))
                return Outcome::Skipped;
            room_free_ = true;
            return Outcome::Working;
        }
        const std::optional<SlotPathText> next = name_of(d.save, at_.newer());
        if (next && writer.replace({next->view(), into->view()})) {
            at_ = at_.newer();
            return Outcome::Working;
        }
    }
    if (!writer.replace({d.temp, into->view()}))
        return Outcome::Skipped;
    if (last_ == kNewestSaveCopy)
        return Outcome::Kept;
    step_ = Step::Clear;
    return Outcome::Working;
}

SaveBackupJob::Outcome SaveBackupJob::clear_(const Desk& d, CardWriter& writer) {
    if (const std::optional<SlotPathText> spare = spare_of(d.save))
        (void)writer.remove(spare->view());
    return Outcome::Kept;
}

bool SaveBackupJob::open_pair_(const Desk& d, SaveCopyNo older) {
    const std::optional<SlotPathText> older_name = name_of(d.save, older);
    const std::optional<SlotPathText> newer_name = name_of(d.save, older.newer());
    if (!older_name || !newer_name)
        return false;
    auto o = d.card.open(older_name->view(), OpenMode::Read);
    if (!o)
        return false;
    const auto older_size = (*o)->size();
    if (!older_size)
        return false;
    Pair p{};
    p.older = std::move(*o);
    p.older_size = *older_size;

    if (auto n = d.card.open(newer_name->view(), OpenMode::Read)) {
        if (const auto newer_size = (*n)->size()) {
            p.newer = std::move(*n);
            p.newer_size = *newer_size;
        }
    }
    pair_ = std::move(p);
    return true;
}

std::optional<SaveBackupJob::Stretch> SaveBackupJob::read_pair_(const Desk& d) {
    Pair& p = *pair_;
    const FileSize n = ((proto::kFileStart + p.older_size) - p.at).min(proto::kWeighChunkBytes);
    const FileSize done = p.at - proto::kFileStart;
    const FileSize have = done < p.newer_size ? (p.newer_size - done).min(n) : FileSize{};
    const std::span<std::byte> older = infra::affine::first(d.chunk, n);
    std::span<std::byte> newer = infra::affine::first(infra::affine::from(d.chunk, n), have);
    if (!p.older->read_exact_at(p.at, older))
        return std::nullopt;
    if (!newer.empty() && !p.newer->read_exact_at(p.at, newer))
        newer = {};
    p.at += n;
    return Stretch{.older = older, .newer = newer};
}

}
