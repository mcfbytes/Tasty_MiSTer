// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/staged_save.h"

#include <algorithm>
#include <cerrno>
#include <utility>

#include "infra/byte_view.h"
#include "infra/errno.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "proto/autosave_policy.h"
#include "svc/blank_save.h"

namespace mister::svc {

using proto::FileSize;
using proto::StageState;

Error StagedSave::too_large(infra::ErrorSite at) noexcept {
    return infra::Errno{EFBIG}.refusal(Errc::os, at);
}

bool StagedSave::is_too_large(const Error& e) noexcept {
    return e.code == Errc::os && e.os_errno() == infra::Errno{EFBIG};
}

void StagedSave::take_(proto::StageKey key, std::string_view path) {
    image_.clear();
    key_ = key;
    rev_ = proto::StageRevision{};
    saved_ = proto::StageRevision{};
    blank_ = false;
    declared_blank_.reset();
    proof_ = proto::LoadProof::Proven;
    guarded_ = false;
    withheld_ = false;
    torn_ = false;
    echoed_ = FileSize{};
    loaded_ = proto::kFileStart;
    broken_.reset();
    load_.reset();
    if (!path_.assign(path))
        path_.clear();
}

void StagedSave::take_absent(
    proto::StageKey key,
    std::string_view path,
    infra::OptRef<const BlankSaveSpec> blank
) {
    TASTY_SEAT_BODY(StagedSave);
    take_(key, path);
    present_ = false;
    blank_ = true;
    if (blank && blank->declared())
        declared_blank_ = blank;
    proto::kStageFirstReserve.reserve_in(image_);
    state_ = StageState::Live;
}

void StagedSave::take_loading(
    proto::StageKey key,
    std::string_view path,
    std::unique_ptr<IFile> file,
    FileSize size,
    infra::OptRef<const BlankSaveSpec> blank
) {
    TASTY_SEAT_BODY(StagedSave);
    take_(key, path);
    present_ = true;
    if (blank && blank->declared())
        declared_blank_ = blank;
    guarded_ = !size.empty();
    if (guarded_)
        proof_ = proto::LoadProof::Owed;
    size.resize_in(image_);
    load_ = std::move(file);
    state_ = StageState::Loading;
    if (size.empty())
        step_load();
}

void StagedSave::take_reformatted(
    proto::StageKey key,
    std::string_view path,
    const BlankSaveSpec& blank
) {
    TASTY_SEAT_BODY(StagedSave);
    take_(key, path);
    present_ = true;
    blank.volume.resize_in(image_);
    render_blank(blank, proto::kFileStart, infra::byte_cast<std::uint8_t>(std::span(image_)));
    rev_ = rev_.next();
    state_ = StageState::Live;
}

void StagedSave::step_load() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    if (state_ != StageState::Loading)
        return;
    const FileSize left = (proto::kFileStart + extent()) - loaded_;
    if (!left.empty()) {
        const FileSize n = left.min(proto::kCommitChunkBytes);
        const std::span<std::byte> dst = infra::affine::first(
            infra::affine::from(std::span(image_), loaded_),
            n
        );
        if (auto r = load_->read_exact_at(loaded_, dst); !r) {
            break_(r.error());
            return;
        }
        loaded_ += n;
    }
    if (loaded_ == proto::kFileStart + extent()) {
        load_.reset();
        state_ = StageState::Live;
    }
}

void StagedSave::finish_load() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    while (state_ == StageState::Loading)
        step_load();
}

void StagedSave::break_(Error e) noexcept {
    load_.reset();
    image_.clear();
    broken_ = e;
    state_ = StageState::Broken;
}

void StagedSave::retire() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    load_.reset();
    state_ = StageState::Retiring;
}

void StagedSave::revive() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    state_ = StageState::Live;
}

void StagedSave::release() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    image_ = {};
    load_.reset();
    broken_.reset();
    path_.clear();
    blank_ = false;
    declared_blank_.reset();
    proof_ = proto::LoadProof::Proven;
    guarded_ = false;
    withheld_ = false;
    torn_ = false;
    state_ = StageState::Free;
}

void StagedSave::saved_as(proto::StageRevision rev) noexcept {
    TASTY_SEAT_BODY(StagedSave);
    saved_ = rev;
    present_ = true;
    guarded_ = true;
    proof_ = proto::LoadProof::Proven;
    torn_ = false;
    commits_.add();
}

void StagedSave::found_identical(proto::StageRevision rev) noexcept {
    TASTY_SEAT_BODY(StagedSave);
    saved_ = rev;
    proof_ = proto::LoadProof::Proven;
    torn_ = false;
    skipped_identical_.add();
}

void StagedSave::file_torn() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    torn_ = true;
}

void StagedSave::keep_file(proto::StageRevision rev) noexcept {
    TASTY_SEAT_BODY(StagedSave);
    saved_ = rev;
    blank_ = true;
}

void StagedSave::withhold(proto::StageRevision rev) noexcept {
    TASTY_SEAT_BODY(StagedSave);
    saved_ = rev;
    withheld_ = true;
    withholds_.add();
}

void StagedSave::doubt() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    if (!guarded_)
        return;
    proof_ = proto::LoadProof::Doubted;
    echoed_ = FileSize{};
}

bool StagedSave::holds_no_data() const noexcept {
    if (image_.empty())
        return true;
    if (declared_blank_ && is_declared_blank(*declared_blank_, proto::kFileStart, image()))
        return true;
    const std::byte fill = image_.front();
    return is_erased_value(fill)
        && std::ranges::all_of(image_, [fill](std::byte b) { return b == fill; });
}

bool StagedSave::holds(proto::StageKey key) const noexcept {
    return state_ != StageState::Free && key_ == key;
}

bool StagedSave::resident() const noexcept {
    return state_ == StageState::Live || state_ == StageState::Retiring;
}

FileSize StagedSave::extent() const noexcept {
    return FileSize::of(std::span(image_));
}

std::optional<FileSize> StagedSave::announced() const noexcept {
    if (!present_ && image_.empty())
        return std::nullopt;
    return extent();
}

Ex<infra::ByteCount> StagedSave::read(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(StagedSave);
    if (broken_)
        return std::unexpected(*broken_);
    if (state_ == StageState::Loading) {
        auto n = load_->read_at(at, dst);
        if (!n)
            return std::unexpected(n.error());
        note_served_(infra::ByteCount{*n});
        return infra::ByteCount{*n};
    }
    if (!announced())
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    if (!extent().holds(at))
        return infra::ByteCount{0};
    const std::span<const std::byte> from = infra::affine::from(image(), at);
    const std::size_t n = std::min(from.size(), dst.size());
    std::copy_n(from.begin(), n, dst.begin());
    note_served_(infra::ByteCount{n});
    return infra::ByteCount{n};
}

void StagedSave::note_served_(infra::ByteCount n) noexcept {
    if (proof_ == proto::LoadProof::Owed && !n.empty())
        proof_ = proto::LoadProof::Proven;
}

void StagedSave::note_echo_(proto::FileOffset at, FileSize end) noexcept {
    if (proof_ == proto::LoadProof::Proven || rev_ != proto::StageRevision{})
        return;
    if (at - proto::kFileStart > echoed_)
        return;
    if (end > echoed_)
        echoed_ = end;
    if (echoed_ >= extent())
        proof_ = proto::LoadProof::Proven;
}

bool StagedSave::stays_blank_(proto::FileOffset at, std::span<const std::byte> src) const noexcept {
    if (!blank_ || src.empty())
        return false;
    if (at - proto::kFileStart > extent())
        return false;
    if (declared_blank_)
        return is_declared_blank(*declared_blank_, at, src);
    const std::byte fill = image_.empty() ? src.front() : image_.front();
    return is_erased_value(fill)
        && std::ranges::all_of(src, [fill](std::byte b) { return b == fill; });
}

Ex<infra::ByteCount> StagedSave::write(
    proto::FileOffset at,
    std::span<const std::byte> src,
    TimePoint now
) {
    TASTY_SEAT_BODY(StagedSave);
    if (broken_)
        return std::unexpected(*broken_);
    const FileSize end = (at - proto::kFileStart) + FileSize::of(src);
    if (end > proto::kStagedSaveMaxBytes)
        return std::unexpected(too_large(ERR_SITE()));
    const bool still_blank = stays_blank_(at, src);
    last_write_ = now;
    if (end <= extent()) {
        const std::span<std::byte> dst = infra::affine::from(std::span(image_), at)
                                             .first(src.size());
        if (std::ranges::equal(dst, src)) {
            note_echo_(at, end);
            return infra::ByteCount{src.size()};
        }
        std::ranges::copy(src, dst.begin());
    } else {
        end.resize_in(image_);
        std::ranges::copy(src, infra::affine::from(std::span(image_), at).begin());
    }
    if (still_blank)
        return infra::ByteCount{src.size()};
    blank_ = false;
    withheld_ = false;
    rev_ = rev_.next();
    return infra::ByteCount{src.size()};
}

Ex<FileSize> StagedSave::create(std::span<const std::byte> first, TimePoint now) {
    TASTY_SEAT_BODY(StagedSave);
    auto w = write(proto::kFileStart, first, now);
    if (!w)
        return std::unexpected(w.error());

    if (first.empty() && !present_ && !unsaved()) {
        blank_ = false;
        rev_ = rev_.next();
    }
    return FileSize::of(*w);
}

void StagedSave::want_file() noexcept {
    TASTY_SEAT_BODY(StagedSave);
    if (!blank() && !withheld_)
        return;
    blank_ = false;
    withheld_ = false;
    rev_ = rev_.next();
}

proto::SaveStageRow StagedSave::row() const noexcept {
    proto::SaveStageRow r{};
    r.key = key_;
    r.state = state_;
    r.present = present_;
    r.blank = blank();
    r.rev = rev_;
    r.saved = saved_;
    r.last_write = last_write_;
    r.last_read = last_read_;
    r.commits = commits_;
    r.skipped_identical = skipped_identical_;
    r.faults = faults_;
    r.last_fault = last_fault_;
    r.declines = declines_;
    r.proof = proof_;
    r.withheld = withheld_;
    r.withholds = withholds_;
    return r;
}

}
