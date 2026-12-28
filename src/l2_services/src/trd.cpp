// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/trd.h"

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>

#include "infra/ascii.h"
#include "infra/byte_offset.h"
#include "infra/endian.h"
#include "infra/index_range.h"
#include "infra/indexed_array.h"
#include "infra/run.h"
#include "infra/span_cut.h"
#include "svc/disk_geometry.h"
#include "svc/nib_track.h"
#include "svc/sector_types.h"

namespace mister::svc::trd {
namespace {

using infra::ByteOffset;
using infra::affine::end_of;
using infra::affine::indices;
using infra::affine::operator/;
using proto::FileOffset;
using proto::FileSize;
using proto::kFileStart;
using Cylinders = DiskGeometry::Cylinders;
using Heads = DiskGeometry::Heads;

constexpr FileSize kSectorBytes = kDosSectorBytes;
constexpr FileSize kTrackBytes = kDosTrackBytes;
constexpr SectorSize kSector{std::tuple_size_v<DosSectorBytes>};
constexpr SectorCount kTrackSectors = kSector.whole_in(kTrackBytes);
constexpr SectorCount kOneSector{1};
constexpr FileSize kOneByte{1};

using Sector = std::span<std::byte, std::tuple_size_v<DosSectorBytes>>;

struct TrackTotal {
    std::uint32_t v = 0;
    using affine_count = TrackTotal;

    [[nodiscard]] static constexpr TrackTotal of(Cylinders cylinders, Heads sides) noexcept {
        return TrackTotal{cylinders.v * sides.v};
    }

    [[nodiscard]] constexpr FileSize bytes(FileSize each) const noexcept {
        return each * std::uint64_t{v};
    }

    [[nodiscard]] constexpr SectorCount sectors() const noexcept { return kTrackSectors * v; }

    friend constexpr bool operator==(TrackTotal, TrackTotal) = default;
    friend constexpr auto operator<=>(TrackTotal, TrackTotal) = default;
};

struct LogicalTrack {
    std::uint32_t v = 0;
    using affine_count = TrackTotal;
    using affine_index = LogicalTrack;

    [[nodiscard]] constexpr FileOffset start() const noexcept {
        return kFileStart + TrackTotal{v}.bytes(kTrackBytes);
    }

    [[nodiscard]] constexpr std::byte stored() const noexcept { return static_cast<std::byte>(v); }

    [[nodiscard]] constexpr LogicalTrack next_stored() const noexcept {
        return LogicalTrack{static_cast<std::uint8_t>(v + 1u)};
    }

    friend constexpr bool operator==(LogicalTrack, LogicalTrack) = default;
    friend constexpr auto operator<=>(LogicalTrack, LogicalTrack) = default;
};

constexpr LogicalTrack kSystemTrack{0};
constexpr LogicalTrack kFirstFileTrack{1};

struct FileCount {
    std::uint16_t v = 0;
    using affine_count = FileCount;

    [[nodiscard]] constexpr std::byte stored() const noexcept { return static_cast<std::byte>(v); }

    [[nodiscard]] constexpr FileSize bytes(FileSize each) const noexcept {
        return each * std::uint64_t{v};
    }

    template <class Row>
    [[nodiscard]] std::vector<Row> rows() const {
        return std::vector<Row>(v);
    }

    friend constexpr bool operator==(FileCount, FileCount) = default;
    friend constexpr auto operator<=>(FileCount, FileCount) = default;
};

constexpr FileCount kOneFile{1};

struct Shape {
    static constexpr Heads kBothSides{2};
    static constexpr Cylinders kUnstated{82};
    Cylinders cylinders = kUnstated;
    Heads sides = kBothSides;

    [[nodiscard]] constexpr TrackTotal tracks() const noexcept {
        return TrackTotal::of(cylinders, sides);
    }

    [[nodiscard]] constexpr SectorCount data_sectors() const noexcept {
        return tracks().sectors() - kTrackSectors;
    }

    [[nodiscard]] static constexpr Shape covering(SectorCount used) noexcept {
        constexpr Cylinders kStockCylinders{80};
        constexpr SectorCount kCylinderSectors = kTrackSectors + kTrackSectors;
        const Cylinders need{
            infra::affine::rounded_up_to(kTrackSectors + used, kCylinderSectors) / kCylinderSectors
        };
        return {.cylinders = std::max(kStockCylinders, need), .sides = kBothSides};
    }
};

constexpr Cylinders kMostCylinders{256};

struct Place {
    LogicalTrack track{};
    TrackSector sector{};
};

struct FileCounts {
    FileCount files{};
    FileCount deleted{};
};

class InfoSector {
public:
    explicit InfoSector(Sector bytes) noexcept : bytes_(bytes) {}

    void set_first_free(Place place) noexcept {
        put_(kFreeSector, place.sector.address());
        put_(kFreeTrack, place.track.stored());
    }

    void set_free(SectorCount count) noexcept {
        const std::array<std::byte, 4> word = count.le_bytes();
        std::ranges::copy(
            std::span{word}.first<sizeof(std::uint16_t)>(),
            infra::affine::from(bytes_, kFreeCount).begin()
        );
    }

    void set_files(FileCounts counts) noexcept {
        put_(kFiles, counts.files.stored());
        put_(kDeleted, counts.deleted.stored());
    }

    void format(SectorCount free) noexcept {
        constexpr std::string_view kDiskName = "MiSTer  ";
        constexpr std::byte kTwoSided80{0x16};
        constexpr std::byte kTrdos{0x10};
        put_(kFreeTrack, kFirstFileTrack.stored());
        put_(kDiskType, kTwoSided80);
        put_(kTrdosId, kTrdos);
        set_free(free);
        std::ranges::copy(
            std::as_bytes(std::span{kDiskName}),
            infra::affine::from(bytes_, kName).begin()
        );
    }

private:
    static constexpr ByteOffset kFreeSector{0xE1};
    static constexpr ByteOffset kFreeTrack{0xE2};
    static constexpr ByteOffset kDiskType{0xE3};
    static constexpr ByteOffset kFiles{0xE4};
    static constexpr ByteOffset kFreeCount{0xE5};
    static constexpr ByteOffset kTrdosId{0xE7};
    static constexpr ByteOffset kDeleted{0xF4};
    static constexpr ByteOffset kName{0xF5};

    void put_(ByteOffset at, std::byte value) noexcept { infra::at_index(bytes_, at) = value; }

    Sector bytes_;
};

class Image {
public:
    explicit Image(Shape shape)
        : shape_(shape),
          bytes_(shape.tracks().bytes(kTrackBytes).zeroed<std::vector<std::byte>>()) {}

    [[nodiscard]] Shape shape() const noexcept { return shape_; }

    [[nodiscard]] std::span<std::byte> track(LogicalTrack at) noexcept {
        return infra::affine::first(
            infra::affine::from(std::span{bytes_}, at.start()),
            kTrackBytes
        );
    }

    [[nodiscard]] Sector sector(Place at) noexcept {
        return at.sector.bytes_in(track(at.track)).first<Sector::extent>();
    }

    [[nodiscard]] InfoSector info() noexcept {
        constexpr Place kInfo{.track = kSystemTrack, .sector = TrackSector{8}};
        return InfoSector{sector(kInfo)};
    }

    [[nodiscard]] std::vector<std::byte> release() && noexcept { return std::move(bytes_); }

private:
    Shape shape_;
    std::vector<std::byte> bytes_;
};

template <class Each>
void for_each_sector(Each each) {
    for (std::optional<TrackSector> s = TrackSector{}; s; s = s->next())
        each(*s);
}

void fill_unfound(Sector sector) noexcept {
    constexpr auto kText = std::to_array("ERROR: THIS SECTOR NOT FOUND OR IN NON TR-DOS FORMAT!");
    std::ranges::fill(sector, std::byte{'*'});
    std::ranges::copy(std::as_bytes(std::span{kText}), sector.begin());
}

[[nodiscard]] std::vector<std::byte> unreadable(Shape shape = {}) {
    Image image{shape};
    for (const LogicalTrack track : indices<LogicalTrack>(shape.tracks()))
        for_each_sector([&](TrackSector s) noexcept {
            fill_unfound(image.sector({.track = track, .sector = s}));
        });
    return std::move(image).release();
}

class Source {
public:
    explicit Source(std::span<const std::byte> file) noexcept : file_(file) {}

    [[nodiscard]] FileSize size() const noexcept { return FileSize::of(file_); }

    [[nodiscard]] bool reaches(FileOffset end) const noexcept { return end <= end_of_file(); }

    [[nodiscard]] FileOffset end_of_file() const noexcept { return kFileStart + size(); }

    [[nodiscard]] std::byte byte(FileOffset at) const noexcept {
        return size().holds(at) ? infra::at_index(file_, at) : std::byte{};
    }

    template <class Value>
    [[nodiscard]] Value u8(FileOffset at) const noexcept {
        return load_<Value, std::uint8_t>(at);
    }

    template <class Value>
    [[nodiscard]] Value le16(FileOffset at) const noexcept {
        return load_<Value, std::uint16_t>(at);
    }

    template <class Value>
    [[nodiscard]] Value le32(FileOffset at) const noexcept {
        return load_<Value, std::uint32_t>(at);
    }

    void copy(FileOffset at, std::span<std::byte> out) const noexcept {
        for (std::byte& b : out) {
            b = byte(at);
            at += kOneByte;
        }
    }

    [[nodiscard]] bool starts_with(std::string_view magic) const noexcept {
        const auto want = std::as_bytes(std::span{magic});
        return std::ranges::equal(infra::affine::first_clamped(file_, FileSize::of(want)), want);
    }

private:
    template <class Value, std::unsigned_integral Word>
    [[nodiscard]] Value load_(FileOffset at) const noexcept {
        std::array<std::byte, sizeof(Word)> word{};
        copy(at, word);
        return Value{infra::load_le<Word>(std::span<const std::byte, sizeof(Word)>{word})};
    }

    std::span<const std::byte> file_;
};

constexpr std::string_view kSclMagic = "SINCLAIR";
constexpr FileOffset kSclCountAt = kFileStart + FileSize{kSclMagic.size()};
constexpr FileOffset kSclEntriesAt = kSclCountAt + kOneByte;
constexpr FileSize kSclTail{4};
constexpr SectorCount kStockFreeSectors{2544};

constexpr auto kBootImage = std::to_array<std::uint8_t>({
#include "trd_boot_block.inc"
});
constexpr SectorCount kBootSectors = kSector.whole_in(FileSize{kBootImage.size()});
static_assert(
    kSector.span_of(kBootSectors) == FileSize{kBootImage.size()} && kBootSectors == SectorCount{37}
);

struct SclEntry {

    enum Field : std::size_t { kStart = 9, kLength = 11, kSectors = 13, kEnd = 14 };

    static constexpr FileSize kBytes{kEnd};
    std::array<std::byte, kEnd> bytes{};

    [[nodiscard]] constexpr SectorCount sectors() const noexcept {
        return SectorCount{std::to_integer<std::uint8_t>(bytes[kSectors])};
    }

    [[nodiscard]] constexpr bool deleted() const noexcept {
        constexpr std::byte kDeletedName{0x01};
        return bytes.front() == kDeletedName;
    }

    [[nodiscard]] bool names_boot() const noexcept {
        constexpr std::string_view kBootName = "BOOT    B";
        std::array<char, kBootName.size()> name{};
        std::ranges::transform(
            std::span{bytes}.first<kBootName.size()>(),
            name.begin(),
            [](std::byte b) { return std::to_integer<char>(b); }
        );
        return infra::ieq(std::string_view{name.data(), name.size()}, kBootName);
    }
};

constexpr SclEntry kBootEntry = [] {
    constexpr auto kName = std::to_array("boot    B");
    constexpr auto kNameBytes = std::bit_cast<std::array<std::byte, kName.size()>>(kName);
    constexpr std::byte kBootStartAndLength{0xB4};
    SclEntry entry{};
    std::ranges::copy(kNameBytes | std::views::take(kName.size() - 1), entry.bytes.begin());
    entry.bytes[SclEntry::kStart] = kBootStartAndLength;
    entry.bytes[SclEntry::kLength] = kBootStartAndLength;
    entry.bytes[SclEntry::kSectors] = kBootSectors.le_bytes().front();
    return entry;
}();

class SclCursor {
public:
    explicit SclCursor(Image& image) noexcept : image_(image) {}

    [[nodiscard]] bool full() const noexcept {
        return at_.track >= end_of<LogicalTrack>(image_.shape().tracks());
    }

    void enter(const SclEntry& header) noexcept {
        constexpr infra::ByteCount kEntryBytes{SclEntry::kEnd + 2};
        const std::span<std::byte> entry = infra::affine::from_clamped(
            image_.track(kSystemTrack),
            entry_at_
        );
        entry_at_ += kEntryBytes;
        if (entry.empty())
            return;
        const auto place = std::ranges::copy(header.bytes, entry.begin()).out;
        std::ranges::copy(std::array{at_.sector.address(), at_.track.stored()}, place);
    }

    [[nodiscard]] std::optional<Sector> next() noexcept {
        std::optional<Sector> out{};
        if (!full())
            out.emplace(image_.sector(at_));
        free_ -= kOneSector;
        const std::optional<TrackSector> after = at_.sector.next();
        at_.sector = after.value_or(TrackSector{});
        if (!after)
            at_.track = at_.track.next_stored();
        return out;
    }

    void close(FileCounts counts) noexcept {
        InfoSector info = image_.info();
        info.set_first_free(at_);
        info.set_files(counts);
        info.set_free(free_);
    }

private:
    Image& image_;
    Place at_{.track = kFirstFileTrack, .sector = {}};
    SectorCount free_ = kStockFreeSectors;
    ByteOffset entry_at_{};
};

[[nodiscard]] std::vector<std::byte> from_scl(const Source& source) {
    if (!source.reaches(kSclEntriesAt + kSclTail) || !source.starts_with(kSclMagic))
        return unreadable();
    const FileCount count = source.u8<FileCount>(kSclCountAt);
    const FileOffset data = kSclEntriesAt + count.bytes(SclEntry::kBytes);
    if (!source.reaches(data + kSclTail))
        return unreadable();

    std::vector<SclEntry> entries = count.rows<SclEntry>();
    SectorCount used{};
    FileOffset listed = kSclEntriesAt;
    for (SclEntry& entry : entries) {
        source.copy(listed, entry.bytes);
        listed += SclEntry::kBytes;
        used += entry.sectors();
        if (!source.reaches(data + kSector.span_of(used) + kSclTail))
            return unreadable();
    }
    const Shape shape = Shape::covering(used);
    if (shape.cylinders > kMostCylinders)
        return unreadable();

    Image image{shape};
    image.info().format(shape.data_sectors());

    FileCounts counts{};
    bool boot = true;
    for (const SclEntry& entry : entries) {
        if (entry.deleted())
            counts.deleted += kOneFile;
        counts.files += kOneFile;
        if (entry.names_boot())
            boot = false;
    }

    constexpr FileCount kBootRoom{127};
    SclCursor cursor{image};
    if (boot && counts.files + counts.deleted < kBootRoom) {
        cursor.enter(kBootEntry);
        counts.files += kOneFile;
        for (std::span<const std::byte> rest = std::as_bytes(std::span{kBootImage}); !rest.empty();
             rest = infra::affine::from(rest, kSectorBytes))
            if (const auto out = cursor.next())
                std::ranges::copy(rest.first<Sector::extent>(), out->begin());
    }
    FileOffset at = data;
    for (const SclEntry& entry : entries) {
        if (cursor.full())
            break;
        cursor.enter(entry);
        for (SectorCount left = entry.sectors(); left != SectorCount{} && !cursor.full();
             left -= kOneSector) {
            if (const auto out = cursor.next())
                source.copy(at, *out);
            at += kSectorBytes;
        }
    }
    cursor.close(counts);
    return std::move(image).release();
}

constexpr std::byte kSyncByte{0xA1};
constexpr std::byte kIdMark{0xFE};
constexpr std::byte kDataMark{0xFB};
constexpr std::byte kDeletedMark{0xF8};
constexpr std::byte kGapByte{0x4E};
constexpr std::byte kLeadByte{0x00};

struct TrackRun {
    std::uint32_t v = 0;
    using affine_count = TrackRun;

    [[nodiscard]] constexpr FileSize stored() const noexcept { return FileSize{v}; }

    [[nodiscard]] constexpr FileSize bitmap() const noexcept {
        constexpr std::uint32_t kBitsPerByte = 8;
        return FileSize{infra::affine::div_ceil(v, kBitsPerByte)};
    }

    template <class Row>
    [[nodiscard]] std::vector<Row> rows() const {
        return std::vector<Row>(v);
    }

    friend constexpr bool operator==(TrackRun, TrackRun) = default;
    friend constexpr auto operator<=>(TrackRun, TrackRun) = default;
};

constexpr TrackRun kRawTrackBytes{6250};
constexpr TrackRun kTrackSlack{1024};
constexpr TrackRun kNextByte{1};

struct TrackAt {
    std::uint32_t v = 0;
    using affine_count = TrackRun;
    using affine_index = TrackAt;

    [[nodiscard]] constexpr TrackAt wrapped(TrackRun turn) const noexcept {
        return TrackAt{v % turn.v};
    }

    friend constexpr bool operator==(TrackAt, TrackAt) = default;
    friend constexpr auto operator<=>(TrackAt, TrackAt) = default;
};

using TrackCut = infra::affine::Run<TrackAt>;

struct MfmByte {
    std::byte value{};
    bool sync = false;
};

struct MfmCrc {
    std::uint16_t v = std::numeric_limits<std::uint16_t>::max();

    constexpr void add(std::byte byte) noexcept {
        constexpr std::uint16_t kPoly = 0x1021;
        constexpr std::uint16_t kTop = 0x8000;
        constexpr int kByteBits = 8;
        v = static_cast<std::uint16_t>(v ^ (std::to_integer<unsigned>(byte) << kByteBits));
        for (int bit = 0; bit < kByteBits; ++bit)
            v = static_cast<std::uint16_t>((v << 1) ^ ((v & kTop) != 0 ? kPoly : 0));
    }

    [[nodiscard]] constexpr MfmCrc spoiled() const noexcept {
        return MfmCrc{static_cast<std::uint16_t>(~v)};
    }

    [[nodiscard]] constexpr std::array<std::byte, 2> be_bytes() const noexcept {
        std::array<std::byte, 2> out{};
        infra::store_be<std::uint16_t>(std::span{out}, v);
        return out;
    }
};

struct SectorNumber {
    std::uint8_t v = 1;

    [[nodiscard]] static constexpr SectorNumber of(TrackSector sector) noexcept {
        return SectorNumber{static_cast<std::uint8_t>(sector.v + 1u)};
    }

    [[nodiscard]] constexpr bool is(std::byte stated) const noexcept {
        return std::byte{v} == stated;
    }
};

class MfmTrack {
public:
    explicit MfmTrack(TrackRun length)
        : length_(length),
          bytes_((length + kTrackSlack).rows<MfmByte>()) {}

    void put(TrackAt at, MfmByte byte) noexcept {
        if (holds_(at))
            infra::at_index(bytes_, at) = byte;
    }

    void mark_sync(TrackAt at, bool sync) noexcept {
        if (holds_(at))
            infra::at_index(bytes_, at).sync = sync;
    }

    [[nodiscard]] MfmCrc crc(TrackCut field) const noexcept {
        MfmCrc crc{};
        for (const MfmByte& b : infra::affine::first_clamped(
                 infra::affine::from_clamped(std::span{bytes_}, field.start),
                 field.len
             ))
            crc.add(b.value);
        return crc;
    }

    [[nodiscard]] bool read_sector(SectorNumber number, Sector out) const noexcept;

private:
    [[nodiscard]] bool holds_(TrackAt at) const noexcept {
        return infra::affine::in_bounds(length_ + kTrackSlack, at);
    }

    [[nodiscard]] TrackAt after_(TrackAt at) const noexcept {
        return (at + kNextByte).wrapped(length_);
    }

    [[nodiscard]] MfmByte byte_(TrackAt at) const noexcept {
        return infra::at_index(bytes_, at.wrapped(length_));
    }

    [[nodiscard]] bool sync_mark_(TrackAt at) const noexcept {
        const MfmByte b = byte_(at);
        return b.value == kSyncByte && b.sync;
    }

    [[nodiscard]] std::optional<TrackAt> past_marks_(TrackAt at) const noexcept {
        for (TrackRun left = length_; sync_mark_(at); at = after_(at)) {
            if (left == TrackRun{})
                return std::nullopt;
            left -= kNextByte;
        }
        return at;
    }

    [[nodiscard]] std::optional<TrackAt> next_id_(TrackAt from) const noexcept {
        for (TrackAt pos = from; pos < from + length_; pos += kNextByte) {
            if (!sync_mark_(pos))
                continue;
            const auto mark = past_marks_(after_(pos));
            if (!mark)
                return std::nullopt;
            if (byte_(*mark).value == kIdMark)
                return after_(*mark);
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<TrackAt> past_id_of_(SectorNumber number) const noexcept;

    TrackRun length_;
    std::vector<MfmByte> bytes_;
};

std::optional<TrackAt> MfmTrack::past_id_of_(SectorNumber number) const noexcept {
    constexpr TrackRun kIdBytes{6};
    constexpr TrackRun kNumberAt{2};
    std::optional<TrackAt> first_end{};
    TrackAt end{};

    for (TrackRun turn{}; turn < length_; turn += kNextByte) {
        const auto id = next_id_(end);
        if (!id)
            return std::nullopt;
        end = (*id + kIdBytes).wrapped(length_);
        if (number.is(byte_(*id + kNumberAt).value))
            return end;
        if (!first_end) {
            first_end = end;
        } else if (end == *first_end) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

bool MfmTrack::read_sector(SectorNumber number, Sector out) const noexcept {
    if (length_ == TrackRun{})
        return false;
    const std::optional<TrackAt> id_end = past_id_of_(number);
    if (!id_end)
        return false;
    for (TrackAt pos = *id_end; pos < end_of<TrackAt>(length_ + length_); pos += kNextByte) {
        if (!sync_mark_(pos))
            continue;
        const auto mark = past_marks_(after_(pos.wrapped(length_)));
        if (!mark)
            return false;
        const std::byte kind = byte_(*mark).value;
        if (kind < kDeletedMark || kind > kDataMark)
            return false;
        std::ranges::transform(
            infra::affine::from(std::span{bytes_}, after_(*mark)).first<Sector::extent>(),
            out.begin(),
            &MfmByte::value
        );
        return true;
    }
    return false;
}

void extract(Image& image, LogicalTrack track, const MfmTrack& raw) noexcept {
    for_each_sector([&](TrackSector s) noexcept {
        const Sector out = image.sector({.track = track, .sector = s});
        if (!raw.read_sector(SectorNumber::of(s), out))
            fill_unfound(out);
    });
}

constexpr std::string_view kFdiMagic = "FDI";
constexpr FileOffset kFdiCylindersAt{4};
constexpr FileOffset kFdiSidesAt{6};
constexpr FileOffset kFdiDataAt{10};
constexpr FileOffset kFdiExtraAt{12};
constexpr FileOffset kFdiHeaderEnd{14};

constexpr FileSize kFdiTrackSectors{6};
constexpr FileSize kFdiTrackHeader{7};

constexpr FileSize kFdiSectorFlags{4};
constexpr FileSize kFdiSectorData{5};
constexpr FileSize kFdiSectorHeader{7};
constexpr std::byte kFdiNoData{0x40};
constexpr std::byte kFdiDeletedData{0x80};
constexpr std::byte kFdiCrcOk{0x3F};

struct SizeCode {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr SizeCode of(std::byte stated) noexcept {
        return SizeCode{std::to_integer<std::uint8_t>(stated)};
    }

    [[nodiscard]] constexpr bool known() const noexcept {
        constexpr std::uint8_t kMost = 6;
        return v <= kMost;
    }

    [[nodiscard]] constexpr TrackRun bytes() const noexcept {
        constexpr std::uint32_t kLeast = 128;
        return TrackRun{kLeast << v};
    }
};

struct FdiSector {
    std::array<std::byte, 4> id{};
    std::byte flags{};
    FileOffset data{};

    [[nodiscard]] bool has_data() const noexcept { return (flags & kFdiNoData) == std::byte{}; }

    [[nodiscard]] bool deleted() const noexcept { return (flags & kFdiDeletedData) != std::byte{}; }

    [[nodiscard]] bool crc_ok() const noexcept { return (flags & kFdiCrcOk) != std::byte{}; }

    [[nodiscard]] SizeCode size() const noexcept { return SizeCode::of(id.back()); }
};

struct Gaps {
    TrackRun pulse{1};
    TrackRun first{1};
    TrackRun second{1};
    TrackRun third{1};
    TrackRun sync{1};

    struct Spare {
        TrackRun free{};
        TrackRun a_byte_each{};
    };

    [[nodiscard]] static Gaps spread(const Spare& spare) noexcept {
        constexpr TrackRun kMostSync{12};
        constexpr TrackRun kMostFirst{10};
        constexpr TrackRun kMostSecond{22};
        constexpr TrackRun kMostThird{60};
        const TrackRun each = spare.a_byte_each;
        const TrackRun two_each = each + each;
        Gaps g{};

        TrackRun free = spare.free - (g.first + g.second + g.third + g.sync);
        while (free > TrackRun{}) {
            if (free >= two_each && g.sync < kMostSync) {
                g.sync += kNextByte;
                free -= two_each;
            }
            if (free < each)
                break;
            if (g.first < kMostFirst) {
                g.first += kNextByte;
                free -= each;
            }
            if (free < each)
                break;
            if (g.second < kMostSecond) {
                g.second += kNextByte;
                free -= each;
            }
            if (free < each)
                break;
            if (g.third < kMostThird) {
                g.third += kNextByte;
                free -= each;
            }
            if (free < each)
                break;
            if (g.sync >= kMostSync
                && g.first >= kMostFirst
                && g.second >= kMostSecond
                && g.third >= kMostThird)
                break;
        }
        constexpr TrackRun kPulseRoom{9};
        if (free > two_each + kPulseRoom + kNextByte) {
            g.pulse += kNextByte;
            free -= each;
        }
        if (free > two_each + kPulseRoom)
            g.pulse += kNextByte;
        return g;
    }
};

class TrackPen {
public:
    explicit TrackPen(MfmTrack& track) noexcept : track_(track) {}

    [[nodiscard]] TrackAt at() const noexcept { return at_; }

    void put(MfmByte byte) noexcept {
        track_.put(at_, byte);
        at_ += kNextByte;
    }

    void run(TrackRun count, MfmByte byte) noexcept {
        for (TrackRun left = count; left != TrackRun{}; left -= kNextByte)
            put(byte);
    }
    enum class Crc : bool { Good, Bad };

    void put_crc(TrackAt from, Crc as) noexcept {
        const MfmCrc crc = track_.crc(TrackCut{.start = from, .len = at_ - from});
        for (const std::byte b : (as == Crc::Bad ? crc.spoiled() : crc).be_bytes())
            put({.value = b});
    }

private:
    MfmTrack& track_;
    TrackAt at_{};
};

[[nodiscard]] std::optional<MfmTrack> format_fdi(
    const Source& source,
    std::span<const FdiSector> sectors
) {

    constexpr TrackRun kIdField{2 + 6};
    constexpr TrackRun kDataField{4};
    constexpr TrackRun kLeastGaps{3 + 2};
    TrackRun need{};
    Gaps::Spare spare{};
    for (const FdiSector& s : sectors) {
        need += kIdField + kLeastGaps;
        spare.a_byte_each += kNextByte;
        if (!s.has_data())
            continue;
        if (!s.size().known())
            return std::nullopt;
        need += kDataField + s.size().bytes();
    }
    if (need > kRawTrackBytes)
        return std::nullopt;
    spare.free = kRawTrackBytes - need;
    const Gaps gaps = Gaps::spread(spare);

    constexpr MfmByte kGap{.value = kGapByte};
    constexpr MfmByte kLead{.value = kLeadByte};
    constexpr MfmByte kSync{.value = kSyncByte, .sync = true};
    MfmTrack track{kRawTrackBytes};
    TrackPen pen{track};
    for (const FdiSector& s : sectors) {
        pen.run(gaps.first, kGap);
        pen.run(gaps.sync, kLead);
        const TrackAt id = pen.at();
        pen.run(gaps.pulse, kSync);
        pen.put({.value = kIdMark});
        for (const std::byte b : s.id)
            pen.put({.value = b});
        pen.put_crc(id, TrackPen::Crc::Good);
        pen.run(gaps.second, kGap);
        pen.run(gaps.sync, kLead);
        if (s.has_data()) {
            const TrackAt data = pen.at();
            pen.run(gaps.pulse, kSync);
            pen.put({.value = s.deleted() ? kDeletedMark : kDataMark});
            FileOffset at = s.data;
            for (TrackRun left = s.size().bytes(); left != TrackRun{}; left -= kNextByte) {
                pen.put({.value = source.byte(at)});
                at += kOneByte;
            }
            pen.put_crc(data, s.crc_ok() ? TrackPen::Crc::Good : TrackPen::Crc::Bad);
        }
        pen.run(gaps.third, kGap);
    }
    if (pen.at() < end_of<TrackAt>(kRawTrackBytes))
        pen.run(end_of<TrackAt>(kRawTrackBytes) - pen.at(), kGap);
    return track;
}

[[nodiscard]] std::vector<std::byte> from_fdi(const Source& source) {
    if (!source.reaches(kFdiHeaderEnd) || !source.starts_with(kFdiMagic))
        return unreadable();
    const Shape shape{
        .cylinders = source.le16<Cylinders>(kFdiCylindersAt),
        .sides = source.le16<Heads>(kFdiSidesAt)
    };
    if (shape.cylinders.none()
        || shape.cylinders > kMostCylinders
        || shape.sides.none()
        || shape.sides > Shape::kBothSides)
        return unreadable();
    const FileOffset data = kFileStart + source.le16<FileSize>(kFdiDataAt);
    FileOffset at = kFdiHeaderEnd + source.le16<FileSize>(kFdiExtraAt);
    if (!source.reaches(at + shape.tracks().bytes(kFdiTrackHeader)))
        return unreadable(shape);

    Image image{shape};
    std::vector<FdiSector> sectors{};
    for (const LogicalTrack t : indices<LogicalTrack>(shape.tracks())) {
        if (!source.reaches(at))
            return unreadable(shape);
        const FileOffset track_data = data + source.le32<FileSize>(at);
        if (!source.reaches(track_data))
            return unreadable(shape);
        const SectorCount listed = source.u8<SectorCount>(at + kFdiTrackSectors);
        at += kFdiTrackHeader;
        sectors.clear();
        for (SectorCount left = listed; left != SectorCount{}; left -= kOneSector) {
            FdiSector& s = sectors.emplace_back();
            source.copy(at, s.id);
            s.flags = source.byte(at + kFdiSectorFlags);
            s.data = track_data + source.le16<FileSize>(at + kFdiSectorData);
            if (!source.reaches(s.data))
                return unreadable(shape);
            at += kFdiSectorHeader;
        }
        const std::optional<MfmTrack> track = format_fdi(source, sectors);
        if (!track)
            return unreadable(shape);
        extract(image, t, *track);
    }
    return std::move(image).release();
}

constexpr std::string_view kUdiMagic = "UDI!";
constexpr FileOffset kUdiSizeAt{4};
constexpr FileOffset kUdiVersionAt{8};
constexpr FileOffset kUdiLastCylinderAt{9};
constexpr FileOffset kUdiLastSideAt{10};
constexpr FileOffset kUdiUnusedAt{11};
constexpr FileOffset kUdiExtraAt{12};
constexpr FileOffset kUdiHeaderEnd{16};
constexpr FileSize kUdiTail{4};
constexpr FileSize kUdiLength{2};
constexpr std::byte kUdiMfm{0};

[[nodiscard]] bool udi_tracks_fit(const Source& source, Shape shape) noexcept {
    FileOffset at = kUdiHeaderEnd;
    for (TrackTotal left = shape.tracks(); left != TrackTotal{}; left -= TrackTotal{1}) {
        const std::byte kind = source.byte(at);
        at += kOneByte;
        if (!source.reaches(at + kUdiTail))
            return false;
        if (kind != kUdiMfm) {
            at += source.le32<FileSize>(at) + kUdiTail;
            continue;
        }
        const TrackRun length = source.le16<TrackRun>(at);
        at += kUdiLength + length.stored();
        if (!source.reaches(at + kUdiTail))
            return false;
        at += length.bitmap();
        if (!source.reaches(at + kUdiTail))
            return false;
    }
    return true;
}

[[nodiscard]] MfmTrack read_udi_track(const Source& source, FileOffset& at) {
    const TrackRun length = source.le16<TrackRun>(at);
    at += kUdiLength;
    MfmTrack track{length};
    for (const TrackAt i : indices<TrackAt>(length)) {
        track.put(i, {.value = source.byte(at)});
        at += kOneByte;
    }
    TrackAt marked{};
    for (FileSize left = length.bitmap(); !left.empty(); left -= kOneByte) {
        const std::byte marks = source.byte(at);
        at += kOneByte;
        for (std::byte bit{1}; bit != std::byte{}; bit <<= 1) {
            track.mark_sync(marked, (marks & bit) != std::byte{});
            marked += kNextByte;
        }
    }
    return track;
}

[[nodiscard]] std::vector<std::byte> from_udi(const Source& source) {
    if (!source.reaches(kUdiHeaderEnd + kUdiTail) || !source.starts_with(kUdiMagic))
        return unreadable();
    const bool stated = source.byte(kUdiVersionAt) == std::byte{}
        && source.byte(kUdiUnusedAt) == std::byte{}
        && source.le32<FileSize>(kUdiExtraAt).empty()
        && source.size() == source.le32<FileSize>(kUdiSizeAt) + kUdiTail;
    const Shape shape{
        .cylinders = source.u8<Cylinders>(kUdiLastCylinderAt).next(),
        .sides = source.u8<Heads>(kUdiLastSideAt).next()
    };
    if (!stated || shape.sides > Shape::kBothSides)
        return unreadable();
    if (!udi_tracks_fit(source, shape))
        return unreadable(shape);

    Image image{shape};
    FileOffset at = kUdiHeaderEnd;
    for (const LogicalTrack t : indices<LogicalTrack>(shape.tracks())) {

        MfmTrack track{TrackRun{}};
        if (at < source.end_of_file()) {
            const std::byte kind = source.byte(at);
            at += kOneByte;
            if (kind == kUdiMfm) {
                track = read_udi_track(source, at);
            } else {
                track = MfmTrack{kRawTrackBytes};
                at += source.le32<FileSize>(at) + kUdiTail;
            }
        }
        extract(image, t, track);
    }
    return std::move(image).release();
}

}

std::vector<std::byte> to_trd(std::span<const std::byte> file, Container container) {
    const Source source{file};
    switch (container) {
        case Container::Scl:
            return from_scl(source);
        case Container::Fdi:
            return from_fdi(source);
        case Container::Udi:
            return from_udi(source);
    }
    return unreadable();
}

}
