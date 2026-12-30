// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "app/all_leases_home.h"
#include "app/park_receipt.h"
#include "app/program_guard.h"
#include "app/stream_io.h"
#include "infra/ascii.h"
#include "infra/opt_ref.h"
#include "infra/error.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "infra/prelude.h"
#include "hal/board_fleet.h"
#include "hal/bridge_sequencer.h"
#include "hal/entry_verdict.h"
#include "hal/rbf_digest.h"
#include "hal/source_image.h"
#include "hal/program_geometry.h"

namespace mister::hal {
class IFpgaProgrammer;
}

namespace mister::svc {
class IFile;
class Vfs;
}

namespace mister::app {

inline constexpr std::size_t kContainerHeaderBytes = 16;
inline constexpr proto::FileSize kContainerHeader{kContainerHeaderBytes};

inline constexpr proto::FileOffset kPayloadAt = proto::kFileStart + kContainerHeader;

inline constexpr std::size_t kProgramBufferBytes = 64u * 1024u;

inline constexpr hal::ChunkBytes kProgramBufferChunk{
    static_cast<std::uint32_t>(kProgramBufferBytes)
};

struct PayloadWindow {
    proto::FileOffset base{};
    proto::FileSize length{};
};

[[nodiscard]] Ex<PayloadWindow> container_window(
    std::span<const std::byte> hdr,
    proto::FileSize fsz
);

[[nodiscard]] Ex<PayloadWindow> read_payload_window(svc::IFile& f, proto::FileSize size);

class BitstreamProgrammer {
    TASTY_SEAT_RESIDENT(Main);

public:
    BitstreamProgrammer(
        hal::IFpgaProgrammer& programmer,
        hal::IBridgeSequencer& bridges,
        const svc::Vfs& vfs,
        hal::ChunkBytes chunk
    ) noexcept
        : programmer_(&programmer),
          bridges_(&bridges),
          vfs_(&vfs),
          chunk_bytes_(chunk.clamped<std::uint32_t>(hal::ChunkBytes{1u}, kProgramBufferChunk)) {}

    BitstreamProgrammer(const BitstreamProgrammer&) = delete;
    BitstreamProgrammer& operator=(const BitstreamProgrammer&) = delete;

    [[nodiscard]] Ex<void> program(
        const ParkReceipt& park,
        AllLeasesHome home,
        std::string_view rel,
        infra::OptRef<IProgramGuard> guard = {},
        const hal::EntryVerdict& verdict = hal::EntryVerdict::no_gate()
    );

    [[nodiscard]] Ex<void> program_at_boot(
        AllLeasesHome home,
        std::string_view rel,
        infra::OptRef<IProgramGuard> guard = {},
        const hal::EntryVerdict& verdict = hal::EntryVerdict::no_gate()
    );

    [[nodiscard]] bool gates_entry() const noexcept;

    [[nodiscard]] Ex<hal::EntryVerdict> admit(std::string_view rel);

    [[nodiscard]] Ex<hal::RbfDigest> image_digest(std::string_view rel);

    [[nodiscard]] bool bridges_down() const noexcept { return bridges_down_; }

    void serve_scanout() noexcept;
    [[nodiscard]] bool scanout_unread() const noexcept;

    void blank_scanout() noexcept;
    void restore_scanout(hal::AfterBlack after) noexcept;

    void serve_rate(hal::RateMethod method) noexcept;
    [[nodiscard]] std::optional<os::Deadline> rate_due() const noexcept;
    [[nodiscard]] bool rate_offered() const noexcept;

    [[nodiscard]] bool programmed() const;

private:
    class VfsSourceImage final : public hal::ISourceImage {
        TASTY_SEAT_RESIDENT(Main);

    public:
        VfsSourceImage(
            const svc::Vfs& vfs,
            std::string_view rel,
            std::span<std::byte> buf
        ) noexcept;
        [[nodiscard]] Ex<std::span<std::byte>> read_at(
            os::FileOffset at,
            std::span<std::byte> into
        ) override;
        [[nodiscard]] Ex<std::span<std::byte>> read_manifest(std::span<std::byte> into) override;
        [[nodiscard]] Ex<hal::RbfDigest> digest() override;

    private:
        [[nodiscard]] Ex<void> open_();
        const svc::Vfs& vfs_;
        std::string_view rel_;
        std::span<std::byte> buf_;
        StreamFile src_{};
        PayloadWindow win_{};
    };

    [[nodiscard]] Ex<void> run_(
        std::string_view rel,
        infra::OptRef<IProgramGuard> guard,
        const hal::EntryVerdict& admitted
    );

    hal::IFpgaProgrammer* programmer_;
    hal::IBridgeSequencer* bridges_;
    const svc::Vfs* vfs_;
    bool bridges_down_ = false;
    std::uint32_t chunk_bytes_;
    alignas(64) std::array<std::byte, kProgramBufferBytes> buf_{};
};

consteval bool program_geometry_fits_every_board() {
    return hal::every_measured_program_geometry([](const hal::ProgramGeometry& g) consteval {
        return g.is_valid(
            infra::ByteCount{kProgramBufferBytes},
            hal::AlignBytes{alignof(BitstreamProgrammer)}
        );
    });
}

static_assert(
    program_geometry_fits_every_board(),
    "a board's program chunk must fit the buffer, keep its quantum and its alignment"
);
static_assert(kProgramBufferBytes >= kContainerHeaderBytes);

static_assert(sizeof(BitstreamProgrammer) < 128u * 1024u);

}
