// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/c64/c64_loader.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "cores/held_image_file.h"
#include "cores/c64/easyflash_save_name.h"
#include "infra/ascii.h"
#include "infra/span_cut.h"
#include "svc/card_dirs.h"

namespace mister::cores::c64 {

Ex<LoadPlan> C64Loader::plan(const LoadAsk& ask, const proto::StatusWord&) {
    TASTY_SEAT_BODY(C64Loader);
    LoadPlan plan{};
    plan.count = 1;
    if (!infra::iends_with(ask.path, kCartExt))
        return plan;

    CrtHeader header{};
    if (auto file = vfs_.open(ask.path, svc::OpenMode::Read))
        (*file)->read_prefix_at(proto::kFileStart, std::as_writable_bytes(std::span(header)));
    plan.rows[0].derived = EasyFlashImage::named_by(header);
    return plan;
}

Ex<std::optional<std::string>> C64Loader::saved_(std::string_view name) const {
    for (const FolderName& folder : {folders_.save, folders_.former}) {
        if (folder.empty())
            continue;
        std::string save = svc::card_rel({svc::kSavesDir, folder.view(), name});
        const auto there = vfs_.probe().presence(save);
        if (!there)
            return std::unexpected(there.error());
        if (*there == svc::StorageProbe::Presence::Present)
            return save;
    }
    return std::optional<std::string>{};
}

Ex<std::unique_ptr<svc::IFile>> C64Loader::source(
    const LoadAsk& ask,
    std::unique_ptr<svc::IFile> raw
) {
    TASTY_SEAT_BODY(C64Loader);
    framed_ = false;
    from_save_ = false;
    packets_skipped_ = infra::Tally{};
    std::unique_ptr<svc::IFile> file = std::move(raw);

    if (!ask.picked_only) {
        if (const std::optional<infra::PathText> name = save_name_of(ask.path)) {
            const auto save = saved_(name->view());
            if (!save)
                return std::unexpected(save.error());
            if (*save) {
                auto opened = vfs_.open(**save, svc::OpenMode::ReadWhole);
                if (!opened)
                    return std::unexpected(opened.error());
                file = std::move(*opened);
                from_save_ = true;
            }
        }
    }
    if (file == nullptr)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    const auto size = file->size();
    if (!size)
        return std::unexpected(size.error());
    if (*size < kCrtHeaderBytes)
        return std::unexpected(size->refusal(Errc::bad_format, ERR_SITE()));
    CrtHeader header{};
    if (auto r = file->read_exact_at(proto::kFileStart, std::as_writable_bytes(std::span(header)));
        !r) {
        return std::unexpected(r.error());
    }
    EasyFlashImage image{header};
    ChipPacket packet{};
    for (proto::FileOffset at = proto::kFileStart + kCrtHeaderBytes;; at += kChipPacketBytes) {
        const proto::FileSize got = proto::FileSize::of(
            file->read_prefix_at(at, std::as_writable_bytes(std::span(packet)))
        );
        if (got.empty())
            break;

        std::ranges::fill(infra::affine::from(std::span<std::uint8_t>(packet), got), kErased);
        if (!image.place(packet))
            packets_skipped_.add();
    }
    header_ = header;
    framed_ = true;
    return std::make_unique<HeldImageFile>(std::move(image).release());
}

Ex<void> C64Loader::finish(infra::OptRef<ICoreWindow>) {
    TASTY_SEAT_BODY(C64Loader);
    return {};
}

std::span<const std::uint8_t> C64Loader::facts() const noexcept {
    TASTY_SEAT_BODY(C64Loader);
    if (!framed_)
        return {};
    return header_;
}

}
