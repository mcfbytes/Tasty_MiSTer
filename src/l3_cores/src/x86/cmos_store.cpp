// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/cmos_store.h"

#include <utility>
#include <vector>

#include "cores/x86/cmos_checksum.h"
#include "cores/x86/cmos_file.h"
#include "cores/x86/x86_bus_poll.h"
#include "cores/x86/x86_cmos_keep.h"
#include "hal/types.h"
#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/prelude.h"
#include "proto/uio_opcodes.h"

namespace mister::cores::x86 {

namespace {

constexpr infra::ByteCount kReadBytes{kX86CmosBytes * proto::DiskAct::kWordBytes};
static_assert(kReadBytes <= infra::ByteCount{proto::kDiskActBytes});

[[nodiscard]] X86CmosImage registers_in(
    std::span<const std::byte, proto::kDiskActBytes> bytes
) noexcept {
    X86CmosImage image{};
    std::span<const std::byte> rest = bytes;
    for (std::byte& reg : image) {
        reg = hal::LinkWord::load_le(rest.first<proto::DiskAct::kWordBytes>()).low_lane();
        rest = rest.subspan(proto::DiskAct::kWordBytes);
    }
    return image;
}

}

CmosStore::CmosStore(const svc::Vfs& vfs, const os::IClock& clock, std::string path)
    : vfs_(vfs),
      clock_(clock),
      writer_(vfs),
      path_(std::move(path)) {}

void CmosStore::started() noexcept {
    TASTY_SEAT_BODY(CmosStore);
    phase_ = Phase::Open;
    out_ = Out::None;
    unsettled_.reset();
    told_ = false;
    saved_ = read_cmos_file(vfs_, path_);
    if (saved_)
        saved_ = without_clock(*saved_);
    due_ = clock_.now() + kPeriod;
}

void CmosStore::closing() noexcept {
    TASTY_SEAT_BODY(CmosStore);
    if (phase_ != Phase::Open)
        return;
    phase_ = Phase::Closing;
    last_reads_ = {};
    due_ = clock_.now();
}

void CmosStore::forget() noexcept {
    TASTY_SEAT_BODY(CmosStore);
    phase_ = Phase::Shut;
    out_ = Out::None;
    saved_.reset();
    unsettled_.reset();
}

proto::DiskAct CmosStore::start() noexcept {
    TASTY_SEAT_BODY(CmosStore);
    const Instant now = clock_.now();
    if (phase_ == Phase::Shut || now < due_)
        return proto::DiskAct::none();
    const bool last = phase_ == Phase::Closing;
    out_ = last ? Out::Last : Out::Turn;

    due_ = last ? now + kReadAgain : now + kPeriod;
    return proto::DiskAct::in(proto::word(proto::UioOp::DmaRead), kReadBytes).at(kRtcBase);
}

void CmosStore::take(std::span<const std::byte, proto::kDiskActBytes> bytes) noexcept {
    TASTY_SEAT_BODY(CmosStore);
    const Out out = std::exchange(out_, Out::None);
    if (out == Out::None)
        return;
    const bool settled = judge_(registers_in(bytes));

    if (out != Out::Last)
        return;
    last_reads_.add();
    if (settled || last_reads_.reached(kLastReads))
        phase_ = Phase::Shut;
}

std::optional<CmosStore::Instant> CmosStore::next_turn() const noexcept {
    if (phase_ == Phase::Shut)
        return std::nullopt;
    return due_;
}

ServantNotice CmosStore::take_notice() noexcept {
    TASTY_SEAT_BODY(CmosStore);
    return std::exchange(notice_, ServantNotice::None);
}

bool CmosStore::judge_(const X86CmosImage& read) noexcept {
    const std::optional<X86CmosImage> before = std::exchange(unsettled_, std::nullopt);
    if (!plausible_cmos(read))
        return true;
    const X86CmosImage image = without_clock(read);
    if (saved_ && same_cmos(*saved_, image))
        return true;
    const bool sum_holds = CmosChecksum::of(image) == CmosChecksum::stored_in(image);
    if (!sum_holds && !(before && same_cmos(*before, image))) {
        unsettled_ = image;
        return false;
    }
    store_(image);
    return true;
}

void CmosStore::store_(const X86CmosImage& image) noexcept {
    if (replace_(image)) {
        saved_ = image;
        stores_.add();
        return;
    }
    failures_.add();
    if (phase_ == Phase::Open)
        due_ = clock_.now() + kRetry;
    if (!std::exchange(told_, true))
        notice_ = ServantNotice::WriteError;
}

bool CmosStore::replace_(const X86CmosImage& image) noexcept {
    using NameKind = svc::StorageProbe::NameKind;
    switch (vfs_.probe().name_kind(path_)) {
        case NameKind::Other:
            return false;
        case NameKind::PlainFile:
            if (vfs_.probe().write_protected(path_) || !keep_former_())
                return false;
            break;
        case NameKind::Absent:
            former_kept_ = true;
            break;
    }
    return writer_.replace_file(path_, image.prefix(kCmosRegisters)).has_value();
}

bool CmosStore::keep_former_() noexcept {
    if (former_kept_)
        return true;
    const Ex<std::vector<std::byte>> had = read_cmos_bytes(vfs_, path_);
    former_kept_ = had && writer_.replace_file(path_ + ".bak", *had).has_value();
    return former_kept_;
}

}
