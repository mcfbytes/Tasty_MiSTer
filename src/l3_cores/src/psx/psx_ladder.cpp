// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/psx/psx_ladder.h"

#include <cstddef>

#include "cores/cd_msf.h"
#include "cores/disc_folder_rule.h"
#include "cores/file_slot.h"
#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "proto/types.h"
#include "svc/file.h"
#include "svc/games_home.h"
#include "svc/msf.h"

namespace mister::cores::psx {
namespace {

constexpr std::size_t kSbiHeader = 4;
constexpr std::size_t kSbiBlock = 14;

constexpr IoIndex kCapturedMenuRow{1};

constexpr HeadLba kLibCryptSectors[16] = {
    HeadLba{14105},
    HeadLba{14231},
    HeadLba{14485},
    HeadLba{14579},
    HeadLba{14649},
    HeadLba{14899},
    HeadLba{15056},
    HeadLba{15130},
    HeadLba{15242},
    HeadLba{15312},
    HeadLba{15378},
    HeadLba{15628},
    HeadLba{15919},
    HeadLba{16031},
    HeadLba{16101},
    HeadLba{16167},
};

std::uint8_t bcd_to_dec(std::uint8_t bcd) {
    return proto::PackedBcd{bcd}.value();
}

}

void PsxLadder::decide_stage_edge_() {
    stage_save_ = false;
    stage_assets_ = false;
    facts_.reset = disc_restart() == DiscRestart::Yes;
    if (!mount_answer().plan.data_first_track)
        return;
    if (DiscFolderRule::same_folder(vfs_, last_dir_, image_path())) {
        report_.restart_withheld = !noreset_ && withheld_by_folder_();
        return;
    }

    if (!noreset_ && !last_dir_.empty())
        noreset_ = DiscFolderRule::declined(vfs_, last_dir_);
    stage_assets_ = !noreset_ && disc_restart() != DiscRestart::No;
    facts_.reset = facts_.reset || stage_assets_;

    last_dir_.assign(infra::dir_or_empty(image_path()));
    stage_save_ = true;
}

std::uint16_t PsxLadder::scan_libcrypt_() const {
    std::unique_ptr<svc::IFile> sbi;
    const std::string_view game_id = mount_answer().plan.game_id.view();
    if (!game_id.empty()) {
        std::string zipped = svc::games_dir(folders_.home.view(), vfs_);
        zipped += "/sbi.zip/";
        zipped.append(game_id);
        zipped += ".sbi";
        if (auto f = vfs_.open(zipped, svc::OpenMode::Read))
            sbi = std::move(*f);
    }
    if (sbi == nullptr && !image_path().empty()) {
        const std::string_view img = image_path();
        std::string cand{img.size() > 4 ? img.substr(0, img.size() - 4) : img};
        cand += ".sbi";
        if (auto f = vfs_.open(cand, svc::OpenMode::Read))
            sbi = std::move(*f);
    }
    if (sbi == nullptr)
        return 0;

    std::uint8_t buf[1024];
    auto rd = sbi->read_at(proto::kFileStart, infra::byte_cast<std::byte>(std::span(buf)));
    if (!rd || rd->empty())
        return 0;
    const std::span<const std::uint8_t> sbi_bytes = rd->first_in(
        std::span<const std::uint8_t>(buf)
    );
    std::uint16_t mask = 0;
    for (std::size_t i = 0;; ++i) {
        const std::size_t pos = kSbiHeader + i * kSbiBlock;
        if (pos + 3 > sbi_bytes.size())
            break;
        const svc::Msf msf{
            bcd_to_dec(sbi_bytes[pos]),
            bcd_to_dec(sbi_bytes[pos + 1]),
            bcd_to_dec(sbi_bytes[pos + 2])
        };
        const HeadLba lba = HeadLba::of(msf);
        for (unsigned m = 0; m < 16; ++m) {
            if (kLibCryptSectors[m] == lba)
                mask |= static_cast<std::uint16_t>(1u << (15 - m));
        }
    }
    return mask;
}

WideIoIndex PsxLadder::menu_file_index() const {
    std::uint8_t ext_idx = 0;
    const std::string_view ext = infra::extension(image_path());
    const std::string_view want = ext.empty() ? ext : ext.substr(1);
    for (const FileSlot& s : profile_.slots) {
        if (s.index != profile_.staging.disc_slot)
            continue;
        const std::string_view fields = s.extensions;
        for (std::size_t o = 0; o + 3 <= fields.size(); o += 3) {
            const std::string_view cand = fields.substr(o, 3);
            if (infra::ieq(cand, want)) {
                ext_idx = static_cast<std::uint8_t>(o / 3);
                break;
            }
        }
        break;
    }
    return WideIoIndex::of(kCapturedMenuRow, ext_idx);
}

Ex<bool> PsxLadder::on_step(ILadderHost& host) {
    TASTY_SEAT_BODY(PsxLadder);
    switch (rung_) {
        case Rung::MountDisc: {

            if (image_path().empty()) {
                if (mount_bounded(host, std::string_view{}) == MountState::Pending)
                    return false;
                rung_ = Rung::Eject;
                return false;
            }
            const MountState ms = mount_bounded(host, image_path());
            if (ms == MountState::Pending)
                return false;
            if (ms == MountState::Failed) {
                rung_ = Rung::Eject;
                return false;
            }
            report_.disc_mounted = true;
            decide_stage_edge_();
            facts_.libcrypt_mask = scan_libcrypt_();
            report_.same_game = !stage_save_;
            report_.bios_found = false;
            rung_ = Rung::Bios;
            row_.rewind();
            return false;
        }

        case Rung::Bios: {

            if (!stage_assets_) {
                rung_ = Rung::MemCard;
                return false;
            }
            if (const auto at = row_.current()) {
                const BootAsset& row = *at;
                auto hit = load_row(host, row);
                if (!hit)
                    return std::unexpected(hit.error());
                if (*hit == AssetWait::Pending)
                    return false;
                row_.advance();
                if (*hit == AssetWait::Ready) {
                    report_.bios_found = true;
                    rung_ = Rung::MemCard;
                }
                return false;
            }
            rung_ = Rung::MemCard;
            return false;
        }

        case Rung::MemCard: {

            const bool automount_off = host_value(
                                           host.status_word(),
                                           profile_.host_bits,
                                           HostFact::SaveAutomountInhibit
                                       )
                != proto::FieldValue{};
            if (stage_save_ && !automount_off) {

                if (auto r = resolve_dir_save_(image_dir()); !r)
                    return std::unexpected(r.error());
                if (!prepare_save(host, save_name()))
                    return false;

                if (half_ == Half::Fresh) {
                    if (!profile_.staging.save
                        || !order_set_index(host, WideIoIndex::of(profile_.staging.save->slot)))
                        return false;
                    half_ = Half::FirstOrdered;
                }
                if (!order_mount_save(host, save_name(), false))
                    return false;
                report_.save_mounted = true;
                half_ = Half::Fresh;
            }
            rung_ = Rung::DiscPayload;
            return false;
        }

        case Rung::DiscPayload:

            if (half_ == Half::Fresh) {
                ss_gen_ = host.next_act();
                ss_due_ = os::Deadline::at_point(now() + kSaveStateHoldBound);
                half_ = host.order_savestates(image_path(), ss_gen_) ? Half::FirstOrdered
                                                                     : Half::Settled;
            }
            if (half_ == Half::FirstOrdered) {
                if (!host.savestates_answered().at_or_past(ss_gen_)) {
                    if (!ss_due_.expired_at(now()))
                        return false;
                    report_.savestate_hold_expired = true;
                }
                half_ = Half::Settled;
            }

            if (!order_disc_payload(host, facts_))
                return false;
            half_ = Half::Fresh;
            rung_ = Rung::Announce;
            return false;

        case Rung::Announce: {

            if (half_ == Half::Fresh) {
                if (!order_set_index(host, menu_file_index()))
                    return false;
                half_ = Half::FirstOrdered;
            }
            if (!order_announce_disc(host, mount_answer().plan.disc_size_bytes))
                return false;
            half_ = Half::Fresh;
            rung_ = Rung::Done;
            return true;
        }

        case Rung::Eject:

            if (!order_announce_disc(host, proto::FileSize{}))
                return false;
            rung_ = Rung::Done;
            return true;

        case Rung::Done:
            return true;
    }
    return true;
}

}
