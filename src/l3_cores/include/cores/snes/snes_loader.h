// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "cores/core_folders.h"
#include "cores/loader.h"
#include "cores/loader_context.h"
#include "cores/snes/snes_rom.h"
#include "cores/snes_types.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::cores::snes {

class SnesLoader final : public ILoader {
    TASTY_SEAT_RESIDENT(Main);

public:
    SnesLoader() = default;
    explicit SnesLoader(const LoaderContext& ctx) noexcept;

    [[nodiscard]] Ex<LoadPlan> plan(const LoadAsk& ask, const proto::StatusWord& status) override;
    [[nodiscard]] Ex<std::unique_ptr<svc::IFile>> source(
        const LoadAsk& ask,
        std::unique_ptr<svc::IFile> raw
    ) override;

    [[nodiscard]] Ex<void> finish(infra::OptRef<ICoreWindow>) override {
        TASTY_SEAT_BODY(SnesLoader);
        return {};
    }

    [[nodiscard]] std::span<const std::uint8_t> facts() const noexcept override {
        TASTY_SEAT_BODY(SnesLoader);
        return {};
    }

    [[nodiscard]] LoadNotice notice() const noexcept override {
        TASTY_SEAT_BODY(SnesLoader);
        return bios_missing_ ? LoadNotice{.text = "Cannot open bsx_bios.rom!"} : LoadNotice{};
    }

    [[nodiscard]] std::optional<svc::Crc32> content_key() const noexcept override {
        TASTY_SEAT_BODY(SnesLoader);
        return key_;
    }

private:
    struct RomShape {
        std::array<std::uint8_t, kHeaderBlockBytes> header{};
        proto::FileSize base;
        proto::FileSize payload;
        proto::FileSize padded;
        svc::Crc32 key;
    };

    [[nodiscard]] Ex<RomShape> shape_of_(svc::IFile& file, proto::FileSize size);
    [[nodiscard]] Ex<std::unique_ptr<svc::IFile>> source_bs_(
        const LoadAsk& ask,
        std::unique_ptr<svc::IFile> raw
    );
    [[nodiscard]] static Ex<std::unique_ptr<svc::IFile>> source_spc_(
        const LoadAsk& ask,
        std::unique_ptr<svc::IFile> raw
    );

    [[nodiscard]] Ex<std::unique_ptr<svc::IFile>> keyed_(
        std::unique_ptr<svc::IFile> made,
        proto::FileSize from
    );
    [[nodiscard]] Ex<std::unique_ptr<svc::IFile>> open_bios_(std::string_view picked) const;

    infra::OptRef<const svc::Vfs> vfs_{};
    FolderName home_{};
    std::optional<svc::Crc32> key_{};
    bool bios_missing_ = false;

    struct Analysis {
        HeaderAddr addr{};
        CartSniff sniff{};
    };

    [[nodiscard]] Analysis analyze_(std::span<const std::uint8_t> image) noexcept;
};

}
