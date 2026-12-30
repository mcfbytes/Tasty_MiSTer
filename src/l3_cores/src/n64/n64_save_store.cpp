// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/n64/n64_save_store.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "cores/n64/n64_cpak.h"
#include "cores/n64/n64_save_attach.h"
#include "cores/n64/n64_save_layout_key.h"
#include "infra/byte_view.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/card_dirs.h"
#include "svc/read_bounded.h"
#include "svc/save_stage_keeper.h"

namespace mister::cores::n64 {

namespace {

constexpr std::string_view kShareSuffix = ".sav";
constexpr std::string_view kBackupSuffix = "_bak.sav";
constexpr std::uint8_t kErased = 0xFF;
using Presence = svc::StorageProbe::Presence;

}

SaveChannelStore::SaveChannelStore(
    const svc::Vfs& vfs,
    infra::OptRef<xthread::WakeFlag> activity,
    infra::OptRef<svc::MountRefusalCell> refusals,
    infra::OptRef<svc::SaveStageKeeper> keeper
) noexcept
    : vfs_(vfs),
      card_(vfs),
      activity_(activity),
      refusals_(refusals),
      keeper_(keeper) {}

bool SaveChannelStore::all_blank_(std::span<const std::uint8_t> image) const noexcept {
    if (image.empty())
        return true;
    const std::uint8_t head = image[0];
    if (head != 0x00 && head != kErased)
        return false;
    for (std::size_t i = 1; i < image.size(); ++i) {
        if (image[i] != head)
            return false;
    }
    return true;
}

void SaveChannelStore::adopt_(const SavePlan& plan) noexcept {
    for (OpenPartition& part : parts_)
        part.release();
    plan_ = plan;
    layout_ = plan_.layout();
    key_ = proto::ImageTag{};
}

void SaveChannelStore::note_tag(proto::ImageTag tag) noexcept {
    TASTY_SEAT_BODY(SaveChannelStore);
    const SaveLayoutKey asked = layout_key_from_tag(tag);
    if (asked.tpak_port)
        close_lent_pak_();
    if (layout_.count.none() || tag == key_)
        return;
    const SaveLayout live = expand_save_layout(asked);
    if (!live.valid || live.count != layout_.count) {
        layout_errors_.add();
        return;
    }
    layout_ = live;
    key_ = tag;
}

void SaveChannelStore::close_lent_pak_() noexcept {
    for (SaveRow row{}; row != layout_.count.end(); row = row.next()) {
        if (!plan_.rows[row].port1_pak || !parts_[row].is_open())
            continue;
        parts_[row].close();
        lent_paks_.add();
    }
}

Ex<std::size_t> SaveChannelStore::render_(const SaveOrder& o) {
    const std::size_t sz = o.bytes;
    std::memset(blank_, 0, sz);
    const auto moved = migrate_(o);
    if (!moved)
        return std::unexpected(moved.error());
    if (*moved)
        return sz;
    const auto taken = take_former_(o);
    if (!taken)
        return std::unexpected(taken.error());
    if (*taken)
        return sz;
    switch (o.create) {
        case CreateImage::ControllerPak: {
            auto serial = cpak::random_serial();
            if (!serial)
                return std::unexpected(serial.error());
            cpak::render(
                *serial,
                std::span<std::uint8_t, cpak::kImageBytes>(blank_, cpak::kImageBytes)
            );
            return sz;
        }
        case CreateImage::Blank:
            break;
        case CreateImage::Never:
        case CreateImage::SharedCartSave:
            std::unreachable();
    }
    std::memset(blank_, kErased, sz);
    return sz;
}

Ex<bool> SaveChannelStore::migrate_(const SaveOrder& o) {
    const std::string_view old = plan_.stock.view();
    if (old.empty())
        return false;
    const auto there = vfs_.probe().presence(old);
    if (!there)
        return std::unexpected(there.error());
    if (*there == Presence::Absent)
        return false;
    auto f = vfs_.open(old, svc::OpenMode::ReadWhole);
    if (!f)
        return std::unexpected(f.error());
    auto on_disk = (*f)->size();
    if (!on_disk)
        return std::unexpected(on_disk.error());
    const std::uint64_t end = std::min<std::uint64_t>(
        on_disk->file_word<std::uint64_t>(),
        kMaxPartitionBytes
    );
    if (o.offset >= end)
        return false;
    const std::size_t sz = o.bytes;
    const auto want = static_cast<std::size_t>(std::min<std::uint64_t>(sz, end - o.offset));
    const proto::FileOffset from{o.offset};
    auto got = (*f)->read_at(from, std::as_writable_bytes(std::span<std::uint8_t>(blank_, want)));
    if (!got)
        return std::unexpected(got.error());
    if (got->empty() || all_blank_(std::span<const std::uint8_t>(blank_, sz)))
        return false;
    const std::span<std::uint8_t> slot(blank_, sz);
    if (plan_.rows[o.row].byteswap)
        word_reverse_.normalize(got->first_in(slot));
    std::ranges::fill(got->past_in(slot), kErased);
    migrated_.add();
    return true;
}

Ex<bool> SaveChannelStore::take_former_(const SaveOrder& o) {
    if (plan_.former.empty())
        return false;
    const std::string was = svc::card_rel(
        {svc::kSavesDir, plan_.former.view(), infra::basename(o.path.view())}
    );
    const auto there = vfs_.probe().presence(was);
    if (!there)
        return std::unexpected(there.error());
    if (*there == Presence::Absent)
        return false;
    auto f = vfs_.open(was, svc::OpenMode::ReadWhole);
    if (!f)
        return std::unexpected(f.error());
    const std::span<std::uint8_t> slot(blank_, o.bytes);
    auto got = (*f)->read_at(proto::kFileStart, std::as_writable_bytes(slot));
    if (!got)
        return std::unexpected(got.error());
    if (got->empty() || all_blank_(got->first_in(slot)))
        return false;
    std::ranges::fill(got->past_in(slot), kErased);
    migrated_.add();
    return true;
}

Ex<void> SaveChannelStore::create_(const SaveOrder& o, std::size_t bytes) {
    const std::span<const std::byte> image = std::as_bytes(
        std::span<const std::uint8_t>(blank_, bytes)
    );
    if (auto r = card_.replace_file(o.path.view(), image); !r)
        return r;
    creates_.add();
    return {};
}

Ex<void> SaveChannelStore::copy_pak_(const svc::MoveNames& names, proto::FileSize bytes) {
    auto data = svc::read_bounded(vfs_, names.from, bytes);
    if (!data)
        return std::unexpected(data.error());
    data->resize(bytes.file_word<std::size_t>(), std::byte{0});
    return card_.replace_file(names.to, *data);
}

Ex<bool> SaveChannelStore::keep_backup_(std::string_view save) {
    SavePath backup{};
    const bool named = save.ends_with(kShareSuffix)
        && backup.assign(save.substr(0, save.size() - kShareSuffix.size()))
        && backup.append(kBackupSuffix);
    if (!named)
        return false;
    const auto there = vfs_.probe().presence(backup.view());
    if (!there)
        return std::unexpected(there.error());
    if (*there == Presence::Present)
        return true;

    const auto data = svc::read_bounded(vfs_, save, proto::FileSize{kMaxPartitionBytes});
    return data && card_.replace_file(backup.view(), *data).has_value();
}

Ex<SavePath> SaveChannelStore::seat_pak_(const SaveOrder& o) {
    const std::string_view save = o.path.view();
    SaveOrder plain = o;
    plain.path = plan_.pak_plain;
    plain.create = CreateImage::Blank;
    if (plain.path.empty())
        return std::unexpected(o.row.refusal(Errc::mount_failed, ERR_SITE()));
    const proto::FileSize bytes{o.bytes};

    const auto plain_there = vfs_.probe().presence(plain.path.view());
    if (!plain_there)
        return std::unexpected(plain_there.error());
    const auto save_there = vfs_.probe().presence(save);
    if (!save_there)
        return std::unexpected(save_there.error());
    const bool had_plain = *plain_there == Presence::Present;

    const auto make_plain = [&]() -> Ex<SavePath> {
        const auto there = vfs_.probe().presence(plain.path.view());
        if (!there)
            return std::unexpected(there.error());
        if (*there == Presence::Present)
            return plain.path;
        const auto n = render_(plain);
        if (!n)
            return std::unexpected(n.error());
        if (auto r = create_(plain, *n); !r)
            return std::unexpected(r.error());
        return plain.path;
    };
    if (*save_there == Presence::Absent) {

        if (had_plain) {
            if (auto r = copy_pak_({.from = plain.path.view(), .to = save}, bytes); !r)
                return std::unexpected(r.error());
            creates_.add();
        } else {
            const auto n = render_(plain);
            if (!n)
                return std::unexpected(n.error());
            if (auto r = create_(o, *n); !r)
                return std::unexpected(r.error());
        }
        return o.path;
    }

    if (!had_plain)
        (void)copy_pak_({.from = save, .to = plain.path.view()}, bytes);
    const auto kept = keep_backup_(save);
    if (!kept)
        return std::unexpected(kept.error());
    if (*kept)
        return o.path;
    return make_plain();
}

Ex<proto::FileSize> SaveChannelStore::open_extent(
    proto::SlotIndex slot,
    const svc::BlockCtl::StorageOrder& order
) {
    TASTY_SEAT_BODY(SaveChannelStore);
    auto extent = open_row_(slot, order);
    if (!extent)
        note_refusal_(slot, svc::MountRefusal::SaveNotOpened);
    return extent;
}

void SaveChannelStore::note_refusal_(proto::SlotIndex slot, svc::MountRefusal why) noexcept {
    if (refusals_)
        refusals_->publish(svc::MountRefusalNote{.slot = slot, .reason = why});
}

Ex<proto::FileSize> SaveChannelStore::open_row_(
    proto::SlotIndex slot,
    const svc::BlockCtl::StorageOrder& order
) {

    release(slot);
    const auto attach = SaveAttach::decode(order.view());
    if (!attach)
        return std::unexpected(slot.refusal(Errc::mount_failed, ERR_SITE()));
    const SaveOrder& o = attach->order;

    if (o.bytes > kMaxPartitionBytes)
        return std::unexpected(o.row.refusal(Errc::mount_failed, ERR_SITE()));
    if (!parts_.find(o.row))
        return std::unexpected(o.row.refusal(Errc::slot_range, ERR_SITE()));
    if (attach->plan)
        adopt_(*attach->plan);

    parts_[o.row].claim(slot);
    parts_[o.row].close();
    if (o.path.view().empty()) {
        return std::unexpected(o.row.refusal(Errc::mount_failed, ERR_SITE()));
    }
    if (o.create == CreateImage::SharedCartSave) {
        const auto use = seat_pak_(o);
        if (!use)
            return std::unexpected(use.error());

        if (use->view() != o.path.view())
            note_refusal_(slot, svc::MountRefusal::SaveNotBackedUp);
        return parts_[o.row].open(card_, use->view());
    }
    if (o.create != CreateImage::Never) {
        const auto there = vfs_.probe().presence(o.path.view());
        if (!there)
            return std::unexpected(there.error());
        if (*there == Presence::Absent) {
            auto n = render_(o);
            if (!n)
                return std::unexpected(n.error());
            if (auto r = create_(o, *n); !r)
                return std::unexpected(r.error());
        }
    }
    return parts_[o.row].open(card_, o.path.view());
}

void SaveChannelStore::release(proto::SlotIndex slot) noexcept {
    TASTY_SEAT_BODY(SaveChannelStore);
    for (OpenPartition& part : parts_) {
        if (part.claimed_by(slot))
            part.release();
    }
}

Ex<proto::FileSize> SaveChannelStore::OpenPartition::open(
    svc::CardWriter& card,
    std::string_view path
) {
    auto f = card.open(path, svc::OpenMode::ReadWrite);
    if (!f)
        return std::unexpected(f.error());
    auto size = (*f)->size();
    if (!size)
        return std::unexpected(size.error());
    file_ = std::move(*f);
    on_disk_ = *size;
    return on_disk_;
}

Ex<infra::ByteCount> SaveChannelStore::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(SaveChannelStore);
    const std::uint64_t offset = (at - proto::kFileStart).file_word<std::uint64_t>();
    if (layout_.count.none()) {
        stray_.add();
        return infra::ByteCount{0};
    }
    bool noted = false;
    std::size_t done = 0;
    while (done < dst.size()) {
        auto hit = layout_.locate(offset + done);
        if (!hit)
            break;
        const auto room = static_cast<std::size_t>(hit->rest.length);
        const std::size_t want = std::min(dst.size() - done, room);
        const auto f = parts_[hit->row].file();
        if (!f)
            break;
        if (!noted) {
            if (activity_)
                activity_->request();
            noted = true;
        }
        const proto::FileOffset row_at{hit->rest.offset};
        const std::span<std::byte> slot = dst.subspan(done, want);
        auto got = f->read_at(row_at, slot);
        if (!got)
            break;
        if (plan_.rows[hit->row].byteswap) {
            word_reverse_.normalize(infra::byte_cast<std::uint8_t>(got->first_in(slot)));
        }

        got->zero_past_in(slot);
        done += want;
    }
    return infra::ByteCount{done};
}

Ex<infra::ByteCount> SaveChannelStore::write_at(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(SaveChannelStore);
    if (keeper_)
        keeper_->note_image_write();
    const auto written = write_rows_(at, src);
    if (keeper_)
        keeper_->note_image_write();
    return written;
}

Ex<infra::ByteCount> SaveChannelStore::write_rows_(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    const std::uint64_t offset = (at - proto::kFileStart).file_word<std::uint64_t>();
    if (layout_.count.none()) {
        stray_.add();
        return infra::ByteCount{0};
    }

    if (auto head = layout_.locate(offset); head
        && parts_[head->row].is_open()
        && !parts_[head->row].on_disk().holds(proto::FileOffset{head->rest.offset})) {
        clamped_.add();
        return infra::ByteCount{src.size()};
    }
    bool noted = false;
    std::size_t done = 0;
    while (done < src.size()) {
        auto hit = layout_.locate(offset + done);
        if (!hit)
            break;
        const auto room = static_cast<std::size_t>(hit->rest.length);
        const std::size_t want = std::min({src.size() - done, room, kMaxSliceBytes});
        OpenPartition& part = parts_[hit->row];
        const auto f = part.file();
        if (!f)
            break;

        const proto::FileOffset row_at{hit->rest.offset};
        const std::size_t fits = part.on_disk().clamp_write(row_at, want);
        if (fits != want)
            clamped_.add();
        if (fits == 0) {
            done += want;
            continue;
        }
        if (!noted) {
            if (activity_)
                activity_->request();
            noted = true;
        }

        std::memcpy(scratch_, src.data() + done, fits);
        if (plan_.rows[hit->row].byteswap) {
            word_reverse_.normalize(std::span<std::uint8_t>(scratch_, fits));
        }

        auto existing = f->read_at(
            row_at,
            infra::byte_cast<std::byte>(std::span<std::uint8_t>(compare_, fits))
        );
        if (existing
            && *existing == infra::ByteCount{fits}
            && std::memcmp(compare_, scratch_, fits) == 0) {
            unchanged_.add();
            done += want;
            continue;
        }
        auto n = f->write_at(
            row_at,
            infra::byte_cast<const std::byte>(std::span<const std::uint8_t>(scratch_, fits))
        );
        if (!n || *n != infra::ByteCount{fits})
            break;

        if (auto fl = f->flush(); !fl)
            break;
        done += want;
    }
    return infra::ByteCount{done};
}

}
