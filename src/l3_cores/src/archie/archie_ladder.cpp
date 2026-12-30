// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/archie/archie_ladder.h"

#include <algorithm>
#include <ctime>
#include <optional>
#include <utility>
#include <variant>

#include "cores/archie/archie_config.h"
#include "cores/cmos_image.h"
#include "infra/byte_view.h"
#include "infra/span_cut.h"
#include "os/local_time.h"
#include "svc/file.h"
#include "svc/read_bounded.h"

namespace mister::cores::archie {

namespace {

static_assert(
    ArchieCore::kRomSlot.below<kLadderCarrySlots>(),
    "the ROM slot's path rides the host's carry"
);
static_assert(
    ArchieCore::kHdd0Slot.below<kLadderCarrySlots>()
        && ArchieCore::kHdd1Slot.below<kLadderCarrySlots>(),
    "each hard disk's path rides the host's carry"
);

}

ArchieLadder::ArchieLadder(const CoreProfile& profile, const LadderContext& ctx)
    : BootLadder(profile, ctx) {
    const std::size_t n = std::min(ctx.slot_paths.size(), paths_.size());
    std::copy_n(ctx.slot_paths.begin(), n, paths_.begin());
    switch (ctx.kind()) {
        case LadderContext::ArmKind::Restore:
            config_.assign(std::get<LadderContext::RestoreArm>(ctx.arm).config);
            boots_ = true;
            rung_ = Rung::Restore;
            break;
        case LadderContext::ArmKind::Reset:

            rung_ = Rung::Rom;
            break;
        case LadderContext::ArmKind::Mount: {
            const auto& mount = std::get<LadderContext::MountArm>(ctx.arm);
            if (mount.slot == ArchieCore::kRomSlot && !mount.image.empty()) {
                rom_path_().assign(mount.image);
                rung_ = Rung::Bind;
            } else if (mount.slot == ArchieCore::kHdd0Slot || mount.slot == ArchieCore::kHdd1Slot) {
                slot_path_(mount.slot).assign(mount.image);
                pick_ = mount.slot;
                rung_ = Rung::DiskPick;
            }
            break;
        }
        case LadderContext::ArmKind::CoreStart:
            break;
        case LadderContext::ArmKind::kCount:
            break;
    }
}

Ex<bool> ArchieLadder::on_step(ILadderHost& host) {
    TASTY_SEAT_BODY(ArchieLadder);
    switch (rung_) {
        case Rung::Restore:
            restore_();
            rung_ = Rung::Hold;
            return false;
        case Rung::Hold:
            if (!hold_reset_(host))
                return false;
            rung_ = Rung::Disk0;
            return false;
        case Rung::Disk0:
            return bind_disk_(host, ArchieCore::kHdd0Slot, Rung::Disk1);
        case Rung::Disk1:
            return bind_disk_(host, ArchieCore::kHdd1Slot, Rung::Bind);
        case Rung::DiskPick:
            return pick_ ? bind_disk_(host, *pick_, Rung::Done) : true;
        case Rung::Bind:
            return bind_rom_(host);
        case Rung::Rom:
            return rom_rung_(host);
        case Rung::Cmos:
            return cmos_rung_(host);
        case Rung::Release:
            if (!release_reset_(host))
                return false;
            rung_ = Rung::Done;
            return true;
        case Rung::Done:
            return true;
    }
    return true;
}

void ArchieLadder::restore_() {
    if (config_.empty())
        return;
    auto f = vfs_.open(config_, svc::OpenMode::ReadWhole);
    if (!f)
        return;
    const auto size = (*f)->size();
    if (!size || *size != svc::FileSize{ArchieConfig::kBytes})
        return;
    const auto blob = svc::read_bounded(**f, ArchieConfig::kBytes);
    if (!blob || blob->size() != ArchieConfig::kBytes)
        return;
    const ArchieConfig c = ArchieConfig::decode(
        ArchieConfig::ConstImage{blob->data(), ArchieConfig::kBytes}
    );
    rom_path_().assign(c.rom_img.view());
    slot_path_(ArchieCore::kHdd0Slot).assign(c.hdd_img[0].view());
    slot_path_(ArchieCore::kHdd1Slot).assign(c.hdd_img[1].view());
}

Ex<bool> ArchieLadder::bind_disk_(ILadderHost& host, IoIndex slot, Rung next) {
    const std::string& path = slot_path_(slot);
    if (!path.empty() || pick_) {
        const auto ordered = order_bind_mount(host, slot, path);
        if (!ordered)
            return std::unexpected(ordered.error());
        if (!*ordered)
            return false;
    }
    rung_ = next;
    return rung_ == Rung::Done;
}

Ex<bool> ArchieLadder::bind_rom_(ILadderHost& host) {
    if (rom_path_().empty()) {
        if (const auto found = resolve_row(kDefaultRom))
            rom_path_() = *found;
    }
    if (!rom_path_().empty()) {
        const auto ordered = order_bind_mount(host, ArchieCore::kRomSlot, rom_path_());
        if (!ordered)
            return std::unexpected(ordered.error());
        if (!*ordered)
            return false;
    }
    rung_ = Rung::Rom;
    return false;
}

Ex<bool> ArchieLadder::rom_rung_(ILadderHost& host) {
    if (!pieces_ && load_path_.empty() && !rom_path_().empty()) {
        (void)load_path_.assign(rom_path_());
    }
    const auto wait = load_row(host, kDefaultRom);
    if (!wait)
        return std::unexpected(wait.error());
    if (*wait == AssetWait::Pending)
        return false;
    rung_ = boots_ ? Rung::Cmos : Rung::Done;
    return rung_ == Rung::Done;
}

std::string ArchieLadder::cmos_path_() {
    const auto there = vfs_.probe().presence(kCmosSaved);
    if (!there)
        cmos_unread_ = true;
    const bool saved = there && *there == svc::StorageProbe::Presence::Present;
    const auto stock = resolve_row(kCmosStock);
    if (!stock)
        return saved ? std::string{kCmosSaved} : std::string{};
    if (!saved)
        return *stock;
    const auto ours = vfs_.probe().modified(kCmosSaved);
    const auto theirs = vfs_.probe().modified(*stock);
    return ours && theirs && *theirs > *ours ? *stock : std::string{kCmosSaved};
}

std::vector<std::uint8_t> ArchieLadder::read_cmos_() {
    const std::string path = cmos_path_();
    if (path.empty())
        return {};
    const auto unread = [this] {
        cmos_unread_ = true;
        return std::vector<std::uint8_t>{};
    };
    auto f = vfs_.open(path, svc::OpenMode::ReadWhole);
    if (!f)
        return unread();
    const auto read = svc::read_bounded(**f, proto::FileSize::of(ArchieCore::kCmos.bytes));
    if (!read)
        return unread();
    if (read->empty())
        return {};

    std::vector<std::byte> image = proto::FileSize::of(ArchieCore::kCmos.bytes)
                                       .zeroed<std::vector<std::byte>>();
    const auto got = infra::affine::first_clamped(std::span{*read}, ArchieCore::kCmos.bytes);
    std::ranges::copy(got, image.begin());
    const std::optional<std::tm> local = os::local_now();
    if (!local)
        return unread();
    if (!patch_for_load(ArchieCore::kCmos, compose_rtc(*local), image))
        return unread();
    const auto bytes = infra::byte_cast<const std::uint8_t>(std::span(image));
    return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
}

Ex<bool> ArchieLadder::cmos_rung_(ILadderHost& host) {
    if (!cmos_ && !cmos_read_) {
        cmos_read_ = true;
        std::vector<std::uint8_t> image = read_cmos_();
        if (!image.empty()) {
            auto run = PayloadPieces::held_window(
                std::move(image),
                PayloadPieces::HeldFrame{
                    .dest = ArchieCore::kCmos.index,
                    .framing = host.link_width(),
                    .piece = kCmosPieceWords
                }
            );
            if (!run)
                return std::unexpected(run.error());
            cmos_ = std::move(*run);
        }
    }

    if (cmos_unread_ && !cmos_told_) {
        const std::array<std::uint8_t, 1> fact{ArchieCore::fact_byte(ArchieCore::Fact::CmosUnread)};
        if (!host.order_load_facts(fact))
            return false;
        cmos_told_ = true;
    }
    if (cmos_) {
        const auto pass = cmos_->step(host);
        if (!pass)
            return std::unexpected(pass.error());
        if (*pass != PayloadPieces::Pass::Done)
            return false;
        cmos_.reset();
    }
    rung_ = Rung::Release;
    return false;
}

}
