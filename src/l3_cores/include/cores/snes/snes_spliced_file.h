// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/file.h"

namespace mister::cores::snes::detail {

enum class SpliceSource : std::uint8_t { Held, Picked, Bios };

struct SplicePiece {
    SpliceSource from = SpliceSource::Held;
    proto::FileSize at;
    proto::FileSize bytes;
};

class SnesSplicedFile final : public svc::IFile {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Files {
        std::unique_ptr<svc::IFile> picked;
        std::unique_ptr<svc::IFile> bios;
    };

    SnesSplicedFile(Files files, std::vector<std::uint8_t> held, std::vector<SplicePiece> pieces);

    [[nodiscard]] Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) override;
    [[nodiscard]] Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) override;
    [[nodiscard]] Ex<proto::FileSize> size() const override;
    [[nodiscard]] Ex<void> flush() override;

private:
    [[nodiscard]] Ex<void> read_piece_(
        const SplicePiece& piece,
        proto::FileSize at,
        std::span<std::byte> dst
    );

    std::unique_ptr<svc::IFile> picked_;
    std::unique_ptr<svc::IFile> bios_;
    std::vector<std::uint8_t> held_;
    std::vector<SplicePiece> pieces_;
    proto::FileSize total_{};
};

}
