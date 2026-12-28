// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/dos_share.h"

#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "cores/x86/dos_entry.h"
#include "cores/x86/dos_folder_names.h"
#include "cores/x86/dos_pattern.h"
#include "cores/x86/dos_share_op.h"
#include "cores/x86/long_share_op.h"
#include "cores/x86/long_share_reply.h"
#include "cores/x86/long_share_request.h"
#include "infra/affine.h"
#include "infra/opt_ref.h"
#include "infra/span_cut.h"
#include "svc/file_facts.h"
#include "svc/move_names.h"

namespace mister::cores::x86 {

namespace {

using Kind = HostFileSandbox::Kind;
using Facts = svc::FileFacts;

constexpr infra::ByteCount kObjectNameAt{0};
constexpr infra::ByteCount kRenameLengthAt{0};
constexpr infra::ByteCount kRenameNameAt{1};
constexpr infra::ByteCount kAttrWordAt{0};
constexpr infra::ByteCount kCreateNewAt{1};
constexpr infra::ByteCount kActionWordAt{2};
constexpr infra::ByteCount kModeWordAt{4};
constexpr infra::ByteCount kOpenNameAt{6};
constexpr infra::ByteCount kFindTokenAt{0};
constexpr infra::ByteCount kFindAttrAt{2};
constexpr infra::ByteCount kFindNameAt{3};
constexpr infra::ByteCount kFindCursorAt{2};
constexpr infra::ByteCount kCloseKeyAt{0};
constexpr infra::ByteCount kIoAtAt{0};
constexpr infra::ByteCount kIoKeyAt{4};
constexpr infra::ByteCount kIoCountAt{6};
constexpr infra::ByteCount kWriteDataAt{8};
constexpr MailboxOffset kWriteWindowAt{8};
constexpr std::string_view kWildcards = "?*";

[[nodiscard]] std::string text_at(
    std::span<const std::byte> packet,
    infra::ByteOffset at,
    infra::ByteCount most
) {
    std::string out;
    for (const std::byte b : most.first_in(infra::affine::from_clamped(packet, at))) {
        const char c = std::to_integer<char>(b);
        if (c == '\0')
            break;
        out.push_back(c);
    }
    return out;
}

[[nodiscard]] std::byte byte_at(std::span<const std::byte> packet, infra::ByteOffset at) noexcept {
    const std::span<const std::byte> rest = infra::affine::from_clamped(packet, at);
    return rest.empty() ? std::byte{0} : rest[0];
}

[[nodiscard]] std::span<const std::byte> bytes_at(
    std::span<const std::byte> packet,
    infra::ByteOffset at
) noexcept {
    return infra::affine::from_clamped(packet, at);
}

[[nodiscard]] DosAttr attr_of(const Facts& facts) noexcept {
    return facts.kind == Facts::Kind::Dir ? kDosAttrDirectory : DosAttr{};
}

[[nodiscard]] infra::ByteCount write_body(
    const DosShareReply::Body& body,
    std::span<std::byte> payload
) {
    using BodyKind = DosBodyKind;
    switch (dos_body_kind(body)) {
        case BodyKind::Nothing:
            return {};
        case BodyKind::Written:
            if (const auto* arm = std::get_if<DosShareReply::Written>(&body)) {
                arm->store(payload);
                return arm->length();
            }
            break;
        case BodyKind::Space:
            if (const auto* arm = std::get_if<DosShareReply::Space>(&body)) {
                arm->store(payload);
                return arm->length();
            }
            break;
        case BodyKind::Attribute:
            if (const auto* arm = std::get_if<DosShareReply::Attribute>(&body)) {
                arm->store(payload);
                return arm->length();
            }
            break;
        case BodyKind::Opened:
            if (const auto* arm = std::get_if<DosShareReply::Opened>(&body)) {
                arm->store(payload);
                return arm->length();
            }
            break;
        case BodyKind::Found:
            if (const auto* arm = std::get_if<DosShareReply::Found>(&body)) {
                arm->store(payload);
                return arm->length();
            }
            break;
        case BodyKind::Position:
            if (const auto* arm = std::get_if<DosShareReply::Position>(&body)) {
                arm->store(payload);
                return arm->length();
            }
            break;
        case BodyKind::Data:
            if (const auto* arm = std::get_if<DosShareReply::Data>(&body))
                return arm->length();
            break;
        case BodyKind::Stale:
            if (const auto* arm = std::get_if<DosShareReply::Stale>(&body))
                return arm->length();
            break;
        case BodyKind::Long:
            if (const auto* arm = std::get_if<DosShareReply::Long>(&body)) {
                arm->store(payload);
                return arm->length();
            }
            break;
        case BodyKind::kCount:
            break;
    }
    std::unreachable();
}

}

infra::ByteCount DosShare::declared_length(std::span<const std::byte> packet) noexcept {
    return DosWord::decode(infra::affine::from_clamped(packet, kLengthAt)).bytes();
}

Ex<DosShare::Request> DosShare::decode(std::span<const std::byte> packet) const {
    TASTY_SEAT_BODY(DosShare);
    if (infra::ByteCount{packet.size()} < kHeaderSize) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    const infra::ByteCount length = declared_length(packet);
    if (length >= infra::ByteCount{kDataLength}) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    Request r;
    r.length = mailbox_len(length);
    const std::byte code = infra::affine::from(packet, kFuncAt)[0];
    if (const std::optional<LongShareOp> long_op = long_share_op_of(code)) {
        const auto payload = infra::affine::from_clamped(packet, kPayloadAt);
        r.ask = LongShareRequest::decode(*long_op, length.first_in(payload));
        return r;
    }
    const std::optional<DosShareOp> op = dos_share_op_of(code);
    if (!op)
        return r;
    r.ask = *op;
    switch (*op) {
        case DosShareOp::Rmdir:
        case DosShareOp::Mkdir:
        case DosShareOp::Chdir:
        case DosShareOp::GetAttr:
        case DosShareOp::Delete:
            r.path = DosPath::of(text_at(
                packet,
                kPayloadAt + kObjectNameAt,
                infra::affine::saturating_sub(length, kObjectNameAt)
            ));
            break;
        case DosShareOp::Open:
            r.mode = DosOpenMode::of_bits(byte_at(packet, kPayloadAt + kAttrWordAt));
            r.path = DosPath::of(text_at(
                packet,
                kPayloadAt + kOpenNameAt,
                infra::affine::saturating_sub(length, kOpenNameAt)
            ));
            break;
        case DosShareOp::Create:
            r.if_there = byte_at(packet, kPayloadAt + kCreateNewAt) == std::byte{0}
                ? Request::IfThere::Empty
                : Request::IfThere::Refuse;
            r.path = DosPath::of(text_at(
                packet,
                kPayloadAt + kOpenNameAt,
                infra::affine::saturating_sub(length, kOpenNameAt)
            ));
            break;
        case DosShareOp::SpOpen:
            r.attr = DosAttr::of(byte_at(packet, kPayloadAt + kAttrWordAt));
            r.action = Request::SpOpenAction::of(bytes_at(packet, kPayloadAt + kActionWordAt));
            r.mode = DosOpenMode::decode(bytes_at(packet, kPayloadAt + kModeWordAt));
            r.path = DosPath::of(text_at(
                packet,
                kPayloadAt + kOpenNameAt,
                infra::affine::saturating_sub(length, kOpenNameAt)
            ));
            break;
        case DosShareOp::Close:
            r.file = ShareFileKey::decode(bytes_at(packet, kPayloadAt + kCloseKeyAt));
            break;
        case DosShareOp::Read:
        case DosShareOp::Write:
            r.file = ShareFileKey::decode(bytes_at(packet, kPayloadAt + kIoKeyAt));
            r.at = DosLong::decode(bytes_at(packet, kPayloadAt + kIoAtAt)).offset();
            r.count = DosWord::decode(bytes_at(packet, kPayloadAt + kIoCountAt)).bytes();
            break;
        case DosShareOp::SkfMend:
            r.file = ShareFileKey::decode(bytes_at(packet, kPayloadAt + kIoKeyAt));
            r.displacement = Request::Displacement::of(bytes_at(packet, kPayloadAt + kIoAtAt));
            break;
        case DosShareOp::Rename: {
            const std::uint8_t source_len = std::to_integer<std::uint8_t>(
                byte_at(packet, kPayloadAt + kRenameLengthAt)
            );
            const infra::ByteCount source_at = kRenameNameAt;
            r.path = DosPath::of(text_at(
                packet,
                kPayloadAt + source_at,
                std::min(
                    infra::affine::saturating_sub(length, source_at),
                    infra::ByteCount{source_len}
                )
            ));
            const infra::ByteCount target_at = kRenameNameAt + infra::ByteCount{source_len};
            r.target = DosPath::of(text_at(
                packet,
                kPayloadAt + target_at,
                infra::affine::saturating_sub(length, target_at)
            ));
            break;
        }
        case DosShareOp::FindFirst:
            r.token = DosToken::decode(bytes_at(packet, kPayloadAt + kFindTokenAt));
            r.attr = DosAttr::of(byte_at(packet, kPayloadAt + kFindAttrAt));
            r.path = DosPath::of(text_at(
                packet,
                kPayloadAt + kFindNameAt,
                infra::affine::saturating_sub(length, kFindNameAt)
            ));
            break;
        case DosShareOp::FindNext:
            r.lock = ShareLockKey::decode(bytes_at(packet, kPayloadAt + kCloseKeyAt));
            r.cursor = DosCursor::decode(bytes_at(packet, kPayloadAt + kFindCursorAt));
            break;
        case DosShareOp::Lock:
        case DosShareOp::DiskSpace:
        case DosShareOp::SetAttr:
        case DosShareOp::Qualify:
            break;
    }
    return r;
}

void DosShare::reset() noexcept {
    TASTY_SEAT_BODY(DosShare);
    locks_.clear();
    files_.clear();
    names_.clear();
    long_.reset();
    next_lock_ = ShareLockKey::first();
}

ShareLockKey DosShare::add_lock_(DosToken token) {
    for (auto& [key, lock] : locks_) {
        if (lock.token == token) {
            lock.items.clear();
            return key;
        }
    }
    ShareLockKey key = next_lock_.next();
    while (locks_.contains(key))
        key = key.next();
    next_lock_ = key;
    locks_[key] = Lock{.token = token};
    return key;
}

std::optional<DosShare::Place> DosShare::find_path_(
    const HostFileSandbox& share,
    const DosPath& path,
    LastName last
) {
    if (path.leaves_share())
        return std::nullopt;
    Place at;
    std::span<const std::string> rest = path.parts();
    while (!rest.empty()) {
        const std::string_view part = rest.front();
        rest = rest.subspan(1);
        const bool is_pattern = (rest.empty() && last == LastName::Pattern)
            || part.find_first_of(kWildcards) != std::string_view::npos;
        std::optional<DosFolderNames::Child> child = is_pattern
            ? DosFolderNames::Child{.path = at.path.child(part)}
            : names_.child_named(share, at.path, part, DosFolderNames::NameSet::Dos);
        if (!child)
            return std::nullopt;
        at.folder = std::exchange(at.path, std::move(child->path));
    }

    if (share.kind(at.folder.view()) != Kind::Dir)
        return std::nullopt;
    if (!share.resolve(at.path.view()))
        return std::nullopt;
    return at;
}

Ex<DosShare::Reply> DosShare::serve(Request& asked, HostFileSandbox& share, MailboxWindow& window) {
    TASTY_SEAT_BODY(DosShare);
    switch (asked.kind()) {
        case Request::Kind::Dos:
            if (const auto* op = std::get_if<DosShareOp>(&asked.ask))
                return dos_request_(*op, asked, share, window);
            break;
        case Request::Kind::Long:
            if (const auto* request = std::get_if<LongShareRequest>(&asked.ask))
                return long_request_(*request, share);
            break;
        case Request::Kind::Unknown:
        case Request::Kind::kCount:
            break;
    }
    return failed_(DosError::Unknown);
}

DosShare::Reply DosShare::dos_request_(
    DosShareOp op,
    const Request& asked,
    HostFileSandbox& share,
    const MailboxWindow& window
) {
    switch (op) {
        case DosShareOp::Rmdir:
            return rmdir_(asked, share);
        case DosShareOp::Mkdir:
            return mkdir_(asked, share);
        case DosShareOp::Chdir:
            return chdir_(asked, share);
        case DosShareOp::Close:
            return close_(asked);
        case DosShareOp::Read:
            return read_(asked, window);
        case DosShareOp::Write:
            return write_(asked, window);
        case DosShareOp::Lock:
            return ok_();
        case DosShareOp::DiskSpace:
            return disk_space_(share);
        case DosShareOp::SetAttr:
            return ok_();
        case DosShareOp::GetAttr:
            return get_attr_(asked, share);
        case DosShareOp::Rename:
            return rename_(asked, share);
        case DosShareOp::Delete:
            return delete_(asked, share);
        case DosShareOp::Open:
            return open_(asked, share);
        case DosShareOp::Create:
            return create_(asked, share);
        case DosShareOp::FindFirst:
            return find_first_(asked, share);
        case DosShareOp::FindNext:
            return find_next_(asked);
        case DosShareOp::SkfMend:
            return skf_mend_(asked);
        case DosShareOp::Qualify:
            return qualify_();
        case DosShareOp::SpOpen:
            return sp_open_(asked, share);
    }
    return failed_(DosError::Unknown);
}

DosShare::Reply DosShare::ok_() noexcept {
    return Reply{};
}

DosShare::Reply DosShare::failed_(DosError error) noexcept {
    return Reply{.result = dos_error(error)};
}

DosShare::Reply DosShare::qualify_() noexcept {
    return Reply{.body = Reply::Stale{}};
}

DosShare::Reply DosShare::rmdir_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place)
        return failed_(DosError::PathNotFound);
    return share.remove_dir(place->path.view()) ? ok_() : failed_(DosError::WriteFault);
}

DosShare::Reply DosShare::mkdir_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place)
        return failed_(DosError::PathNotFound);

    if (share.facts(place->path.view()))
        return failed_(DosError::AccessDenied);
    return share.make_dir(place->path.view()) ? ok_() : failed_(DosError::WriteFault);
}

DosShare::Reply DosShare::chdir_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place || share.kind(place->path.view()) != Kind::Dir) {
        return failed_(DosError::PathNotFound);
    }
    return ok_();
}

DosShare::Reply DosShare::close_(const Request& asked) {
    files_.close(asked.file);
    return ok_();
}

DosShare::Reply DosShare::read_(const Request& asked, const MailboxWindow& window) {
    const auto open = files_.find(asked.file);
    if (!open)
        return failed_(DosError::AccessDenied);
    const infra::ByteCount room = std::min(asked.count, infra::ByteCount{window.size()});
    if (room.empty())
        return Reply{.body = Reply::Data{}};
    if (!dos_access_reads(open->access))
        return failed_(DosError::AccessDenied);
    const auto dst = window.at(MailboxSpan{.off = {}, .len = mailbox_len(room)});
    if (!dst)
        return failed_(DosError::AccessDenied);
    const auto got = open->file->read_at(asked.at, *dst);
    if (!got)
        return failed_(DosError::AccessDenied);
    return Reply{.body = Reply::Data{.count = *got}};
}

DosShare::Reply DosShare::write_(const Request& asked, const MailboxWindow& window) {
    const auto open = files_.find(asked.file);
    if (!open)
        return failed_(DosError::AccessDenied);
    const infra::ByteCount room = infra::affine::saturating_sub(
        infra::ByteCount{window.size()},
        kWriteDataAt
    );
    const infra::ByteCount want = std::min(asked.count, room);
    if (want.empty())
        return Reply{.body = Reply::Written{}};
    if (!dos_access_writes(open->access))
        return failed_(DosError::AccessDenied);
    const auto src = window.at(MailboxSpan{.off = kWriteWindowAt, .len = mailbox_len(want)});
    if (!src)
        return failed_(DosError::AccessDenied);
    if (!open->file->write_all_at(asked.at, *src))
        return failed_(DosError::AccessDenied);
    return Reply{.body = Reply::Written{.count = DosWord::of(want)}};
}

DosShare::Reply DosShare::disk_space_(const HostFileSandbox& share) const {
    const DosResult result = dos_ax(DosAx{kSectorsPerCluster});
    const auto space = share.space();
    if (!space) {
        return Reply{
            .result = result,
            .body = Reply::Space{
                .total = kNoVolumeTotal,
                .bytes_per_sector = kStandardSectorBytes,
                .available = kNoVolumeAvailable
            }
        };
    }
    return Reply{
        .result = result,
        .body = Reply::Space{
            .total = Reply::Clusters::of_blocks(space->total),
            .bytes_per_sector = kStandardSectorBytes,
            .available = Reply::Clusters::of_blocks(space->available)
        }
    };
}

DosShare::Reply DosShare::get_attr_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place)
        return failed_(DosError::FileNotFound);
    const auto facts = share.facts(place->path.view());
    if (!facts || facts->kind == Facts::Kind::Other)
        return failed_(DosError::FileNotFound);
    return Reply{
        .body = Reply::Attribute{
            .stamp = DosStamp::of(facts->modified),
            .size = facts->size,
            .attr = attr_of(*facts)
        }
    };
}

DosShare::Reply DosShare::rename_(const Request& asked, HostFileSandbox& share) {
    const auto to = find_path_(share, asked.target, LastName::Host);
    if (!to)
        return failed_(DosError::PathNotFound);
    const auto from = find_path_(share, asked.path, LastName::Host);
    if (!from)
        return failed_(DosError::FileNotFound);

    if (const auto there = share.facts(to->path.view())) {
        const auto mine = share.facts(from->path.view());
        if (!mine || !(mine->id == there->id))
            return failed_(DosError::AccessDenied);
    }
    const auto moved = share.move(svc::MoveNames{.from = from->path.view(), .to = to->path.view()});
    return moved ? ok_() : failed_(DosError::AccessDenied);
}

DosShare::Reply DosShare::delete_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place)
        return failed_(DosError::PathNotFound);
    const std::string_view leaf = asked.path.leaf();
    if (leaf.find_first_of(kWildcards) == std::string_view::npos) {
        if (share.kind(place->path.view()) == Kind::Absent)
            return failed_(DosError::FileNotFound);
        return share.remove(place->path.view()) ? ok_() : failed_(DosError::FileNotFound);
    }
    const auto entries = names_.view(share, place->folder);
    if (!entries)
        return failed_(DosError::FileNotFound);
    const DosPattern pattern = DosPattern::of(leaf);
    bool found = false;
    bool refused = false;
    for (const DosEntry& entry : *entries) {
        if (!pattern.matches(entry.dos))
            continue;
        const SharePath child = place->folder.child(entry.host);
        if (share.kind(child.view()) != Kind::File)
            continue;
        if (share.remove(child.view()))
            found = true;
        else
            refused = true;
    }
    return found && !refused ? ok_() : failed_(DosError::FileNotFound);
}

DosShare::Reply DosShare::opened_(
    const HostFileSandbox& share,
    const Place& place,
    const Request& asked,
    Opening opening
) {
    const ShareFileKey key = files_.add(
        {.file = std::move(opening.file), .access = opening.access}
    );

    const auto facts = share.facts(place.path.view());
    return Reply{
        .body = Reply::Opened{
            .name = Name83::echoed(asked.path.leaf()),
            .stamp = facts ? DosStamp::of(facts->modified) : DosStamp{},
            .size = facts ? facts->size : proto::FileSize{},
            .key = key,
            .extra = opening.extra,
            .mode = opening.mode
        }
    };
}

DosShare::Reply DosShare::open_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place)
        return failed_(DosError::PathNotFound);
    if (share.kind(place->path.view()) != Kind::File)
        return failed_(DosError::FileNotFound);
    const DosOpenMode::Access access = asked.mode.access();
    auto file = share.open(place->path.view(), host_open_mode(access));
    if (!file)
        return failed_(DosError::AccessDenied);
    return opened_(
        share,
        *place,
        asked,
        Opening{
            .file = std::move(*file),
            .access = access,
            .extra = kSpOpenPlain,
            .mode = asked.mode
        }
    );
}

DosShare::Reply DosShare::create_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place)
        return failed_(DosError::PathNotFound);
    if (asked.if_there == Request::IfThere::Refuse
        && share.kind(place->path.view()) == Kind::File) {
        return failed_(DosError::FileExists);
    }
    auto file = share.open(place->path.view(), svc::OpenMode::Truncate);
    if (!file)
        return failed_(DosError::AccessDenied);
    return opened_(
        share,
        *place,
        asked,
        Opening{
            .file = std::move(*file),
            .access = DosOpenMode::Access::ReadWrite,
            .extra = kSpOpenPlain,
            .mode = kDosOpenReadWrite
        }
    );
}

DosShare::Reply DosShare::sp_open_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Host);
    if (!place)
        return failed_(DosError::PathNotFound);
    svc::OpenMode mode = svc::OpenMode::Read;
    DosOpenMode::Access access = DosOpenMode::Access::ReadWrite;
    DosWord extra = kSpOpenPlain;
    if (share.kind(place->path.view()) == Kind::File) {
        switch (asked.action.existing) {
            case Request::Existing::Open: {
                access = asked.mode.access();
                mode = host_open_mode(access);
                extra = kSpOpenOpened;
                break;
            }
            case Request::Existing::Truncate:
                mode = svc::OpenMode::Truncate;
                extra = kSpOpenTruncated;
                break;
            case Request::Existing::Fail:
                return failed_(DosError::AccessDenied);
        }
    } else {
        if (asked.action.missing != Request::Missing::Create || asked.attr.has(kDosAttrHidden)) {
            return failed_(DosError::FileNotFound);
        }
        mode = svc::OpenMode::Create;
        extra = kSpOpenCreated;
    }
    auto file = share.open(place->path.view(), mode);
    if (!file)
        return failed_(DosError::AccessDenied);
    return opened_(
        share,
        *place,
        asked,
        Opening{.file = std::move(*file), .access = access, .extra = extra, .mode = asked.mode}
    );
}

DosShare::Item DosShare::item_of_(const Name83& name, const svc::FileFacts& facts) noexcept {
    return Item{
        .name = name,
        .stamp = DosStamp::of(facts.modified),
        .size = facts.size,
        .attr = attr_of(facts)
    };
}

DosShare::Reply DosShare::find_first_(const Request& asked, HostFileSandbox& share) {
    const auto place = find_path_(share, asked.path, LastName::Pattern);
    if (!place)
        return failed_(DosError::PathNotFound);
    const ShareLockKey key = add_lock_(asked.token);
    const auto entries = names_.view(share, place->folder);
    if (!entries) {
        locks_.erase(key);
        return failed_(DosError::PathNotFound);
    }
    std::vector<Item>& items = locks_[key].items;
    if (asked.attr == kDosAttrVolume) {
        items.push_back(Item{.name = Name83::volume_label(), .attr = kDosAttrVolume});
        return item_reply_(key, DosCursor{});
    }
    const DosPattern pattern = DosPattern::of(asked.path.leaf());
    const bool with_dirs = asked.attr.has(kDosAttrDirectory);

    if (with_dirs && !place->folder.is_root()) {
        for (const std::string_view dots : {std::string_view{"."}, std::string_view{".."}}) {
            const Name83 name = Name83::echoed(dots);
            if (!pattern.matches(name))
                continue;
            if (const auto facts = share.facts(place->folder.child(dots).view())) {
                items.push_back(item_of_(name, *facts));
            }
        }
    }
    for (const DosEntry& entry : *entries) {
        if (!pattern.matches(entry.dos))
            continue;
        const auto facts = share.facts(place->folder.child(entry.host).view());
        if (!facts || facts->kind == Facts::Kind::Other)
            continue;
        if (facts->kind == Facts::Kind::Dir && !with_dirs)
            continue;
        items.push_back(item_of_(entry.dos, *facts));
    }
    return item_reply_(key, DosCursor{});
}

DosShare::Reply DosShare::find_next_(const Request& asked) {
    if (!locks_.contains(asked.lock))
        return failed_(DosError::NoMoreFiles);
    return item_reply_(asked.lock, asked.cursor.next());
}

DosShare::Reply DosShare::item_reply_(ShareLockKey key, DosCursor cursor) {
    const auto it = locks_.find(key);
    if (it == locks_.end())
        return failed_(DosError::NoMoreFiles);
    if (const infra::OptRef<const Item> item = cursor.in<Item>(it->second.items)) {
        return Reply{
            .body = Reply::Found{
                .attr = item->attr,
                .name = item->name,
                .stamp = item->stamp,
                .size = item->size,
                .key = key,
                .cursor = cursor
            }
        };
    }
    locks_.erase(it);
    return failed_(DosError::NoMoreFiles);
}

DosShare::Reply DosShare::skf_mend_(const Request& asked) {
    const auto open = files_.find(asked.file);
    if (!open)
        return failed_(DosError::FileNotFound);
    const auto size = open->file->size();
    if (!size)
        return failed_(DosError::FileNotFound);
    return Reply{.body = Reply::Position{.at = DosLong::of(asked.displacement.from(*size))}};
}

DosShare::Reply DosShare::long_request_(const LongShareRequest& asked, HostFileSandbox& share) {
    const LongShareReply answered = long_.serve(asked, share, files_, names_);
    if (answered.error() != DosError::None)
        return failed_(answered.error());
    const std::span<const std::byte> bytes = answered.bytes();
    if (bytes.size() >= kDataLength)
        return failed_(DosError::AccessDenied);
    return Reply{.body = Reply::Long{.bytes = {bytes.begin(), bytes.end()}}};
}

infra::ByteCount DosShare::encode(const Reply& answered, std::span<std::byte> packet_out) const {
    TASTY_SEAT_BODY(DosShare);
    if (infra::ByteCount{packet_out.size()} < kHeaderSize)
        return {};
    store_dos_result(answered.result, infra::affine::from(packet_out, kResultAt).first<2>());
    const std::span<std::byte> payload = infra::affine::from(packet_out, kPayloadAt);
    const infra::ByteCount length = write_body(answered.body, payload);
    DosWord::of(length).store(infra::affine::from(packet_out, kLengthAt).first<2>());
    return length;
}

}
