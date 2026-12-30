// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/battery_image.h"

#include <algorithm>
#include <utility>

#include "cores/minimig/cd_saves.h"
#include "infra/affine.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "svc/read_bounded.h"

namespace mister::cores::minimig {

BatteryImage::BatteryImage(const svc::Vfs& vfs, const Row& row)
    : vfs_(vfs),
      writer_(vfs),
      row_(row),
      loaded_(row.bytes.size()),
      read_(row.bytes.size()),
      whole_(row.bytes.size()) {}

void BatteryImage::follow(const SavePath& path) noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    if (path == path_)
        return;

    if (load_state_ != Load::Settled) {
        if (written_)
            counts_.blocked.add();
    } else if (written_ && !path_.empty() && !store_to_) {
        store_to_ = path_;
    }
    if (home_ && home_->why == Out::Verify)
        home_.reset();
    path_ = path;
    load_state_ = path_.empty() ? Load::Settled : Load::Owed;
    load_tries_ = {};
    verify_due_.reset();
    written_ = false;
    unsaved_ = false;
}

void BatteryImage::reset() noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    if (load_state_ != Load::Unproven)
        return;
    load_state_ = Load::Owed;
    load_tries_ = {};
}

void BatteryImage::forget() noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    path_ = {};
    status_ = {};
    resets_seen_.reset();
    counts_resets_ = false;
    load_state_ = Load::Settled;
    load_tries_ = {};
    verify_due_.reset();
    written_ = false;
    unsaved_ = false;
    stale_dirt_ = false;
    leaving_ = false;
    store_to_.reset();
    store_tries_ = {};
    read_again_at_ = {};
    has_whole_ = false;
    out_ = Out::None;
    home_.reset();
    counts_ = {};
}

void BatteryImage::on_status(CdStatus status) noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    status_ = status;
    if (!status_.word.intersects(row_.dirty))
        stale_dirt_ = false;

    if (dirty_() && load_state_ != Load::Owed) {
        written_ = true;
        unsaved_ = true;
    }
    const GuestResets now = status.guest_resets();
    if (now.counted())
        counts_resets_ = true;
    if (resets_seen_ && *resets_seen_ != now)
        reset();
    resets_seen_ = now;
}

void BatteryImage::osd_opened() noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    if (!unsaved_ || store_to_ || path_.empty())
        return;
    if (load_state_ == Load::Settled)
        store_to_ = path_;
    else if (load_state_ == Load::Unproven)
        counts_.blocked.add();
}

void BatteryImage::leaving() noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    leaving_ = true;
    if (!written_ || store_to_ || path_.empty())
        return;
    if (load_state_ == Load::Settled)
        store_to_ = path_;
    else if (load_state_ == Load::Unproven)
        counts_.blocked.add();
}

proto::DiskAct BatteryImage::next(Instant now, BulkBytes bulk) noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    if (const std::optional<Home> home = std::exchange(home_, std::nullopt))
        judge_(*home, now);

    if (store_to_)
        return now < read_again_at_ ? proto::DiskAct::none() : dump_(Out::Store);
    if (load_state_ == Load::Owed && !leaving_)
        if (const proto::DiskAct a = load_(now, bulk); a.kind() != proto::DiskAct::Kind::None)
            return a;
    if (verify_due_ && now >= *verify_due_)
        return dump_(Out::Verify);
    return {};
}

std::optional<BatteryImage::Instant> BatteryImage::deadline() const noexcept {
    if (home_)
        return std::nullopt;
    if (store_to_)
        return read_again_at_;
    return verify_due_;
}

void BatteryImage::settled(std::span<const std::byte> bulk) noexcept {
    TASTY_SEAT_BODY(BatteryImage);
    const Out was = std::exchange(out_, Out::None);
    if (was == Out::None || was == Out::Load)
        return;
    if (was == Out::Verify)
        verify_due_.reset();
    std::ranges::copy(infra::affine::first(bulk, row_.bytes), read_.begin());

    stale_dirt_ = false;
    home_ = Home{.why = was, .resets = out_resets_, .written_before = out_written_};
}

proto::DiskAct BatteryImage::load_(Instant now, BulkBytes bulk) noexcept {
    written_ = false;
    unsaved_ = false;
    stale_dirt_ = status_.word.intersects(row_.dirty);
    if (vfs_.probe().name_kind(path_.view()) == svc::StorageProbe::NameKind::Absent) {
        load_state_ = Load::Settled;
        if (row_.no_file == NoFile::KeepChip) {

            written_ = std::exchange(stale_dirt_, false);
            unsaved_ = written_;
            return {};
        }
        std::ranges::fill(loaded_, std::byte{});
    } else if (const std::optional<std::vector<std::byte>> file = read_file_(path_.view())) {
        std::ranges::copy(infra::affine::first(std::span(*file), row_.bytes), loaded_.begin());
    } else {
        load_state_ = Load::Unproven;
        counts_.load_failures.add();
        return {};
    }
    load_state_ = Load::Proving;
    loaded_under_ = status_.guest_resets();
    verify_due_ = now + kVerifyAfter;
    out_ = Out::Load;
    return cd_bus::write_words(row_.at, loaded_, bulk).held();
}

proto::DiskAct BatteryImage::dump_(Out why) noexcept {
    out_ = why;
    out_resets_ = status_.guest_resets();
    out_written_ = dirty_();
    return cd_bus::read_bytes(row_.at, row_.bytes).held();
}

void BatteryImage::judge_(const Home& home, Instant now) noexcept {
    if (home.why == Out::Verify)
        judge_load_(home);
    else if (store_to_)
        judge_store_(home, now);
}

void BatteryImage::judge_load_(const Home& home) noexcept {
    if (load_state_ != Load::Proving)
        return;
    const bool same = std::ranges::equal(read_, loaded_);
    const bool reset_since = loaded_under_ != status_.guest_resets();
    const bool guest_wrote = counts_resets_ && (home.written_before || dirty_());
    if (!same && reset_since) {
        load_state_ = Load::Owed;
        return;
    }
    if (!same && !guest_wrote) {
        load_tries_.add();
        const bool again = !load_tries_.reached(kTries);
        load_state_ = again ? Load::Owed : Load::Unproven;
        if (!again)
            counts_.load_failures.add();
        return;
    }
    load_state_ = Load::Settled;
    if (!same) {
        written_ = true;
        unsaved_ = true;
    }
    if (leaving_ && written_ && !store_to_)
        store_to_ = path_;
}

void BatteryImage::judge_store_(const Home& home, Instant now) noexcept {
    const bool cut = home.resets != status_.guest_resets();
    const bool wrote_since = dirty_();
    if (!cut && (!wrote_since || !one_value(read_))) {
        std::swap(read_, whole_);
        has_whole_ = true;
    }
    if (cut || wrote_since) {
        store_tries_.add();
        if (!store_tries_.reached(kTries)) {
            read_again_at_ = now + kReadAgain;
            return;
        }
    }
    const SavePath to = *store_to_;
    store_to_.reset();
    store_tries_ = {};
    read_again_at_ = {};
    if (!std::exchange(has_whole_, false)) {
        counts_.failures.add();
        return;
    }

    if (save_(to.view(), whole_) && !cut && !wrote_since && to == path_)
        unsaved_ = false;
}

std::optional<std::vector<std::byte>> BatteryImage::read_file_(std::string_view path) const {
    Ex<std::vector<std::byte>> got = svc::read_bounded(
        vfs_,
        path,
        (kFileMost + infra::ByteCount{1}).size()
    );
    if (!got || !row_.bytes.fits_in(std::span{*got}) || kFileMost < infra::ByteCount{got->size()})
        return std::nullopt;
    return std::move(*got);
}

bool BatteryImage::save_(std::string_view path, std::span<const std::byte> image) noexcept {
    std::vector<std::byte> file;
    if (vfs_.probe().name_kind(path) != svc::StorageProbe::NameKind::Absent) {
        std::optional<std::vector<std::byte>> had = read_file_(path);
        if (!had || vfs_.probe().write_protected(path)) {
            counts_.failures.add();
            return false;
        }
        file = std::move(*had);
        const std::span<const std::byte> head = infra::affine::first(
            std::span<const std::byte>(file),
            row_.bytes
        );
        if (std::ranges::equal(head, image))
            return true;
        if (one_value(image) && !one_value(head)) {
            counts_.erases_refused.add();
            return false;
        }
    }
    if (!row_.file_bytes.fits_in(std::span{file}))
        row_.file_bytes.resize_in(file);
    std::ranges::copy(image, file.begin());
    const bool written = writer_.replace_file(path, file).has_value();
    (written ? counts_.written : counts_.failures).add();
    return written;
}

void BatteryImage::add_to(DriveTally& all) const noexcept {
    all.saves_written.add(counts_.written);
    all.save_load_failures.add(counts_.load_failures);
    all.saves_blocked.add(counts_.blocked);
    all.save_erases_refused.add(counts_.erases_refused);
    all.save_failures.add(counts_.failures);
}

}
