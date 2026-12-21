// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/rdb_blocks.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "infra/endian.h"

namespace mister::svc {

namespace {

constexpr std::size_t kLong = 4;
constexpr std::uint32_t kAbsent = 0xFFFFFFFFu;

constexpr std::uint32_t kSummedLongs = 0x40;
constexpr std::size_t kSummedLongsAt = 1;
constexpr std::size_t kChecksumAt = 2;

class Longs {
public:
    explicit Longs(RdbSector& sector) noexcept : sector_(sector) {}

    void put(std::size_t index, std::uint32_t value) noexcept {
        infra::store_be<std::uint32_t>(
            std::span{sector_}.subspan(index * kLong).first<kLong>(),
            value
        );
    }

    template <class Count>
        requires requires(Count c, std::span<std::byte, kLong> out) { c.store_be32(out); }
    void put(std::size_t index, Count count) noexcept {
        count.store_be32(std::span{sector_}.subspan(index * kLong).template first<kLong>());
    }

    void put_bytes(std::size_t index, std::string_view text) noexcept {
        std::ranges::copy(
            std::as_bytes(std::span{text}),
            std::span{sector_}.subspan(index * kLong).begin()
        );
    }

    void seal() noexcept {
        std::uint32_t sum = 0;
        for (std::size_t i = 0; i < kSummedLongs; ++i) {
            sum += infra::load_be<std::uint32_t>(
                std::span<const std::byte>{sector_}.subspan(i * kLong).first<kLong>()
            );
        }
        put(kChecksumAt, std::uint32_t{0} - sum);
    }

private:
    RdbSector& sector_;
};

enum RdbAt : std::size_t {
    kRdbId = 0,
    kRdbHostId = 3,
    kRdbBlockBytes = 4,
    kRdbFlags = 5,
    kRdbBadBlockList = 6,
    kRdbPartitionList = 7,
    kRdbFileSysHeaderList = 8,
    kRdbDriveInit = 9,
    kRdbReserved1 = 10,
    kRdbReserved1Count = 6,
    kRdbCylinders = 16,
    kRdbSectors = 17,
    kRdbHeads = 18,
    kRdbInterleave = 19,
    kRdbPark = 20,
    kRdbWritePreComp = 24,
    kRdbReducedWrite = 25,
    kRdbStepRate = 26,
    kRdbBlocksLo = 32,
    kRdbBlocksHi = 33,
    kRdbLoCylinder = 34,
    kRdbHiCylinder = 35,
    kRdbCylBlocks = 36,
    kRdbHighBlock = 38,
    kRdbDiskVendor = 40,
};

enum PartAt : std::size_t {
    kPartId = 0,
    kPartHostId = 3,
    kPartNext = 4,
    kPartFlags = 5,
    kPartDriveName = 9,
    kEnvTableSize = 32,
    kEnvSizeBlock = 33,
    kEnvSurfaces = 35,
    kEnvSectorPerBlock = 36,
    kEnvBlocksPerTrack = 37,
    kEnvReserved = 38,
    kEnvLowCyl = 41,
    kEnvHighCyl = 42,
    kEnvNumBuffers = 43,
    kEnvMaxTransfer = 45,
    kEnvMask = 46,
    kEnvDosType = 48,
};

constexpr std::uint32_t kRdbTag = 0x5244534Bu;
constexpr std::uint32_t kPartTag = 0x50415254u;
constexpr std::uint32_t kHostId = 0x07;
constexpr std::string_view kVendorText = "DON'T   REPARTITION!    0.00";

constexpr std::byte kNameLength{3};

constexpr std::uint32_t kBlockBytes = DiskGeometry::kSector.block_bytes();
constexpr std::uint32_t kRdbLastLunDiskId = 0x12;
constexpr std::uint32_t kRdbDriveStepRate = 3;

constexpr std::uint32_t kEnvLongs = 0x10;
constexpr std::uint32_t kBlockLongs = kBlockBytes / sizeof(std::uint32_t);
constexpr std::uint32_t kEnvBootBlocks = 2;
constexpr std::uint32_t kEnvBuffers = 30;
constexpr std::uint32_t kEnvMaxTransferBytes = 0xFFFFFF;
constexpr std::uint32_t kEnvAddressMask = 0x7FFFFFFE;
constexpr std::uint32_t kDosFastFileSystem = 0x444F5301;

RdbSector rigid_disk_block(const DiskGeometry& drive) noexcept {
    RdbSector sector{};
    Longs out{sector};
    out.put(kRdbId, kRdbTag);
    out.put(kSummedLongsAt, kSummedLongs);
    out.put(kRdbHostId, kHostId);
    out.put(kRdbBlockBytes, kBlockBytes);
    out.put(kRdbFlags, kRdbLastLunDiskId);
    out.put(kRdbBadBlockList, kAbsent);
    out.put(kRdbPartitionList, std::uint32_t{1});
    out.put(kRdbFileSysHeaderList, kAbsent);
    out.put(kRdbDriveInit, kAbsent);
    for (std::size_t i = 0; i < kRdbReserved1Count; ++i)
        out.put(kRdbReserved1 + i, kAbsent);
    out.put(kRdbCylinders, drive.cylinders);
    out.put(kRdbSectors, drive.sectors);
    out.put(kRdbHeads, drive.heads);
    out.put(kRdbInterleave, std::uint32_t{1});
    out.put(kRdbPark, drive.cylinders);
    out.put(kRdbWritePreComp, drive.cylinders);
    out.put(kRdbReducedWrite, drive.cylinders);
    out.put(kRdbStepRate, kRdbDriveStepRate);
    out.put(kRdbBlocksLo, std::uint32_t{0});
    out.put(kRdbBlocksHi, std::uint32_t{1});
    out.put(kRdbLoCylinder, std::uint32_t{1});
    out.put(kRdbHiCylinder, drive.cylinders.previous());
    out.put(kRdbCylBlocks, drive.cylinder_blocks());
    out.put(kRdbHighBlock, std::uint32_t{1});
    out.put_bytes(kRdbDiskVendor, kVendorText);
    out.seal();
    return sector;
}

RdbSector partition_block(const DiskGeometry& drive, RdbUnit unit) noexcept {
    RdbSector sector{};
    Longs out{sector};
    out.put(kPartId, kPartTag);
    out.put(kSummedLongsAt, kSummedLongs);
    out.put(kPartHostId, kHostId);
    out.put(kPartNext, kAbsent);
    out.put(kPartFlags, std::uint32_t{1});

    const std::array<std::byte, kLong>
        name{kNameLength, std::byte{'D'}, std::byte{'H'}, unit.name_digit()};
    std::ranges::copy(name, std::span{sector}.subspan(kPartDriveName * kLong).begin());
    out.put(kEnvTableSize, kEnvLongs);
    out.put(kEnvSizeBlock, kBlockLongs);
    out.put(kEnvSurfaces, drive.heads);
    out.put(kEnvSectorPerBlock, std::uint32_t{1});
    out.put(kEnvBlocksPerTrack, drive.sectors);
    out.put(kEnvReserved, kEnvBootBlocks);
    out.put(kEnvLowCyl, std::uint32_t{1});
    out.put(kEnvHighCyl, drive.cylinders.previous());
    out.put(kEnvNumBuffers, kEnvBuffers);
    out.put(kEnvMaxTransfer, kEnvMaxTransferBytes);
    out.put(kEnvMask, kEnvAddressMask);
    out.put(kEnvDosType, kDosFastFileSystem);
    out.seal();
    return sector;
}

}

RdbSector virtual_rdb_sector(const DiskGeometry& drive, RdbUnit unit, proto::Lba at) noexcept {
    constexpr proto::Lba kPartitionAt{1};
    if (at == proto::Lba{})
        return rigid_disk_block(drive);
    if (at == kPartitionAt)
        return partition_block(drive, unit);
    return RdbSector{};
}

}
