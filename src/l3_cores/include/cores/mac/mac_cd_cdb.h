// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/mac/mac_cd_address.h"
#include "cores/mac/mac_cd_ports.h"
#include "infra/endian.h"
#include "proto/types.h"
#include "svc/msf.h"
#include "svc/types.h"

namespace mister::cores::mac {

enum class MacCdPlayOp : std::uint8_t {
    Rezero = 0x01,
    Seek6 = 0x0B,
    ModeSelect = 0x15,
    Seek10 = 0x2B,
    PlayAudio10 = 0x45,
    PlayAudioMsf = 0x47,
    PlayAudioTrack = 0x48,
    PauseResume = 0x4B,
    StopPlay = 0x4E,
    PlayAudio12 = 0xA5,
    SonySearch = 0xC8,
    SonyPlay = 0xC9,
    SonyPause = 0xCA,
    SonyStop = 0xCB,
    SonyScan = 0xCD,
};

class MacCdCdb {
public:
    static constexpr std::size_t kBlockBytes = 512;

    enum class Form : std::uint8_t { Block, Msf, Track, None };

    [[nodiscard]] static constexpr std::optional<MacCdCdb> of(
        std::span<const std::byte> request
    ) noexcept {
        if (request.size() < kBlockBytes)
            return std::nullopt;
        return MacCdCdb{request.first<kBlockBytes>()};
    }

    [[nodiscard]] constexpr MacCdPlayOp op() const noexcept {
        return static_cast<MacCdPlayOp>(cdb_[kOpAt]);
    }

    [[nodiscard]] constexpr Form form() const noexcept {
        constexpr unsigned kFormShift = 6;
        return static_cast<Form>(byte_(kFormAt) >> kFormShift);
    }

    [[nodiscard]] constexpr bool flagged() const noexcept {
        return (cdb_[kFlagAt] & kFlag) == kFlag;
    }

    [[nodiscard]] constexpr bool pauses() const noexcept { return cdb_[kFlagAt] == kFlag; }

    [[nodiscard]] constexpr bool resumes() const noexcept {
        return (cdb_[kResumeAt] & std::byte{1}) == std::byte{1};
    }

    [[nodiscard]] constexpr CdAddress block_address() const noexcept {
        const std::uint32_t wide = infra::load_be<std::uint32_t>(cdb_.subspan<kBlockAt, 4>());
        return CdAddress{std::min(wide, CdAddress::kMask)};
    }

    [[nodiscard]] constexpr std::optional<CdAddress> play_block() const noexcept {
        if (all_ones_(cdb_.subspan<kBlockAt, 4>()))
            return std::nullopt;
        return block_address();
    }

    [[nodiscard]] constexpr proto::BlockCount play_length() const noexcept {
        if (op() == MacCdPlayOp::PlayAudio12)
            return proto::BlockCount{infra::load_be<std::uint32_t>(cdb_.subspan<kLength12At, 4>())};
        return proto::BlockCount{infra::load_be<std::uint16_t>(cdb_.subspan<kLength10At, 2>())};
    }

    [[nodiscard]] constexpr CdAddress msf_address() const noexcept {
        return CdAddress::of_absolute_msf(msf_(kMsfAt));
    }

    [[nodiscard]] constexpr std::optional<CdAddress> play_msf() const noexcept {
        if (all_ones_(cdb_.subspan<kMsfAt, 3>()))
            return std::nullopt;
        return msf_address();
    }

    [[nodiscard]] constexpr CdAddress play_msf_end() const noexcept {
        return CdAddress::of_absolute_msf(msf_(kMsfEndAt));
    }

    [[nodiscard]] constexpr CdAddress sony_msf() const noexcept {
        const std::size_t at = op() == MacCdPlayOp::SonyPlay ? kMsfAt : kSonyMsfAt;
        return CdAddress::of_msf(svc::Msf{packed_(at), packed_(at + 1), packed_(at + 2)});
    }

    [[nodiscard]] constexpr std::optional<svc::TrackNumber> sony_track() const noexcept {
        const svc::TrackNumber named{packed_(kSonyTrackAt)};
        return named == svc::TrackNumber{} ? std::nullopt : std::optional{named};
    }

    [[nodiscard]] constexpr std::optional<svc::TrackNumber> first_track() const noexcept {
        const auto named = svc::TrackNumber::truncating(byte_(kFirstTrackAt));
        return named == svc::TrackNumber{} ? std::nullopt : std::optional{named};
    }

    [[nodiscard]] constexpr svc::TrackIndex after_last_track() const noexcept {
        return svc::TrackIndex::truncating(byte_(kLastTrackAt));
    }

    [[nodiscard]] constexpr std::optional<MacCdPorts> mode_ports() const noexcept {
        const std::size_t length = byte_(kListLengthAt);
        if (length < kModeHeader)
            return std::nullopt;
        const std::size_t descriptor = std::to_integer<std::size_t>(block_[kDescriptorLengthAt]);
        std::size_t page = kModeHeader;
        if (descriptor != 0) {
            if (descriptor + kModeHeader > length)
                return std::nullopt;

            if (block_[kBlockLengthAt] != std::byte{0x08}
                || block_[kBlockLengthAt + 1] != std::byte{})
                return std::nullopt;
            page += kModeDescriptor;
        }
        if (page + kPageHeader > length || block_[page] != kAudioControlPage)
            return std::nullopt;
        const auto ports = block_.subspan(page + kPortsAt).first<4>();
        return MacCdPorts{
            .left = {.source = ports[0], .volume = ports[1]},
            .right = {.source = ports[2], .volume = ports[3]}
        };
    }

private:
    enum BlockLayout : std::size_t {
        kDescriptorLengthAt = 3,
        kBlockLengthAt = 10,
        kCdbAt = 496,
        kModeHeader = 4,
        kModeDescriptor = 8,
        kPageHeader = 2,
        kPortsAt = 8,
        kCdbBytes = 12,
    };

    enum CdbLayout : std::size_t {
        kOpAt = 0,
        kFlagAt = 1,
        kBlockAt = 2,
        kMsfAt = 3,
        kFirstTrackAt = 4,
        kListLengthAt = 4,
        kSonyMsfAt = 5,
        kSonyTrackAt = 5,
        kLength12At = 6,
        kMsfEndAt = 6,
        kLastTrackAt = 7,
        kLength10At = 7,
        kResumeAt = 8,
        kFormAt = 9,
    };

    static constexpr std::byte kFlag{0x10};
    static constexpr std::byte kAudioControlPage{0x0E};

    constexpr explicit MacCdCdb(std::span<const std::byte, kBlockBytes> block) noexcept
        : block_(block),
          cdb_(block.subspan<kCdbAt, kCdbBytes>()) {}

    [[nodiscard]] constexpr std::uint32_t byte_(std::size_t at) const noexcept {
        return std::to_integer<std::uint32_t>(cdb_[at]);
    }

    [[nodiscard]] constexpr std::uint8_t packed_(std::size_t at) const noexcept {
        return proto::PackedBcd{std::to_integer<std::uint8_t>(cdb_[at])}.value();
    }

    [[nodiscard]] constexpr svc::Msf msf_(std::size_t at) const noexcept {
        return svc::Msf{
            std::to_integer<std::uint8_t>(cdb_[at]),
            std::to_integer<std::uint8_t>(cdb_[at + 1]),
            std::to_integer<std::uint8_t>(cdb_[at + 2])
        };
    }

    [[nodiscard]] static constexpr bool all_ones_(std::span<const std::byte> field) noexcept {
        return std::ranges::all_of(field, [](std::byte b) { return b == std::byte{0xFF}; });
    }

    std::span<const std::byte, kBlockBytes> block_;
    std::span<const std::byte, kCdbBytes> cdb_;
};

}
