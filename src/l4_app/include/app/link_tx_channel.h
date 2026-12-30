// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "svc/types.h"
#include "app/file_bytes.h"
#include "app/file_intern.h"
#include "app/refused_file.h"
#include "app/interned_file.h"
#include "app/link_bytes.h"
#include "app/link_tx_reader.h"
#include "app/save_ref.h"
#include "cores/fact_files.h"
#include "infra/prelude.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/link_op.h"

namespace mister::app {

template <SeatTag Producer>
class LinkTxChannel final : public ILinkTxReader {
    TASTY_SEAT_MEDIATOR(Any, RT);
    static_assert(
        Producer != SeatTag::RT && Producer != SeatTag::Unbound,
        "the producer is a named seat other than T-RT, which pops"
    );

public:
    using Bytes = LinkBytes<proto::TxSlabId, 20, kLinkTxSlabBytes, Producer, SeatTag::RT>;

    LinkTxChannel() noexcept = default;
    LinkTxChannel(const LinkTxChannel&) = delete;
    LinkTxChannel& operator=(const LinkTxChannel&) = delete;
    ~LinkTxChannel() = default;

    template <class A>
        requires infra::AlternativeOf<A, proto::LinkOp>
    [[nodiscard]] bool push(const A& alt) noexcept {
        return push(infra::make<proto::LinkOp>(alt));
    }

    [[nodiscard]] bool push(const proto::LinkOp& op) noexcept {
        seat_assert<Producer>(ERR_SITE(), "LinkTxChannel::push off the producer seat");
        const std::uint32_t at = tx_.pushed();
        bytes_.send_staged(at);
        files_.send_staged(at);
        return tx_.push(op);
    }

    [[nodiscard]] std::optional<proto::LinkOp> pop() noexcept {
        TASTY_SEAT_BODY_MEDIATOR(LinkTxChannel, B);
        const std::uint32_t q = tx_.popped();
        bytes_.release_before(q);
        files_.release_before(q);
        auto op = tx_.pop();
        if (op) {
            bytes_.take_sent();
            files_.take_sent();
        }
        return op;
    }

    [[nodiscard]] bool drained() const noexcept { return tx_.pushed() == tx_.popped(); }

    [[nodiscard]] Ex<proto::TxSlabId> intern(std::span<const std::uint8_t> bytes) noexcept {
        return bytes_.intern(bytes);
    }

    [[nodiscard]] std::span<const std::uint8_t> bytes(proto::TxSlabId id) const noexcept override {
        TASTY_SEAT_BODY_MEDIATOR(LinkTxChannel, B);
        return bytes_.get(id);
    }

    [[nodiscard]] Ex<void> push_load_facts(
        std::span<const std::uint8_t> facts,
        const cores::FactFiles& files,
        proto::LinkOp::LoadFacts::Mount mount = proto::LinkOp::LoadFacts::Mount::AtClose
    ) {
        seat_assert<Producer>(ERR_SITE(), "LinkTxChannel::push_load_facts off the producer seat");
        if (tx_.size() >= proto::kLinkTxCapacity) {
            return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
        }
        const Ex<proto::FileId> path = stage_path_(files.image);
        if (!path)
            return std::unexpected(path.error());
        const Ex<proto::FileId> second = stage_path_(files.save);
        if (!second) {
            unstage_(*path);
            return std::unexpected(second.error());
        }
        const auto slab = bytes_.intern(facts);
        if (!slab) {
            unstage_(*path);
            unstage_(*second);
            return std::unexpected(slab.error());
        }
        const bool pushed = push(
            proto::LinkOp::LoadFacts{
                .facts = *slab,
                .image = *path,
                .save = *second,
                .mount = mount
            }
        );
        if (!pushed)
            return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
        return {};
    }

    [[nodiscard]] std::expected<proto::FileId, RefusedFile> offer_file(
        FileIntern file,
        const SaveRef& save = {}
    ) {
        const Ex<proto::FileId> s = stage_save_(save);
        if (!s)
            return std::unexpected(RefusedFile{.why = s.error(), .file = std::move(file)});
        file.save = *s;
        auto id = files_.offer(std::move(file));
        if (!id) {
            unstage_(*s);
            id.error().file.save = proto::FileId{};
        }
        return id;
    }

    [[nodiscard]] Ex<proto::FileId> intern_file(FileIntern file) {
        return files_.intern(std::move(file));
    }

    [[nodiscard]] bool stamp_remount(proto::FileId file) noexcept {
        return files_.stamp_remount(file);
    }

    [[nodiscard]] Ex<proto::FileId> intern_file_path(
        std::string_view path,
        proto::FileSize size,
        svc::Crc32 crc = {},
        std::uint32_t aux = 0,
        ContentEdge edge = ContentEdge::Content
    ) {
        return files_.intern_path(path, size, crc, aux, edge);
    }

    [[nodiscard]] Ex<proto::FileId> intern_empty_file(FileIntern&& file) {
        return files_.intern_empty(std::move(file));
    }

    [[nodiscard]] Ex<proto::FileId> intern_file_with_save(FileIntern file, const SaveRef& save) {
        auto id = offer_file(std::move(file), save);
        if (!id)
            return std::unexpected(id.error().why);
        return *id;
    }

    [[nodiscard]] Ex<proto::FileId> intern_empty_file_with_save(
        FileIntern&& file,
        const SaveRef& save
    ) {
        const Ex<proto::FileId> s = stage_save_(save);
        if (!s)
            return std::unexpected(s.error());
        file.save = *s;
        const Ex<proto::FileId> id = intern_empty_file(std::move(file));
        if (!id)
            unstage_(*s);
        return id;
    }

    [[nodiscard]] std::size_t retained_file_bytes() const noexcept {
        return files_.retained_bytes();
    }

    [[nodiscard]] infra::OptRef<const InternedFile> file(proto::FileId id) const noexcept override {
        TASTY_SEAT_BODY_MEDIATOR(LinkTxChannel, B);
        return files_.get(id);
    }

    [[nodiscard]] infra::Tally pushes() const noexcept { return infra::Tally{tx_.pushed()}; }

    [[nodiscard]] const proto::LinkTxRing& ring() const noexcept { return tx_; }

private:
    [[nodiscard]] Ex<proto::FileId> stage_save_(const SaveRef& save) {
        if (!save.any())
            return proto::FileId{};
        return intern_file_path(save.path.view(), save.bytes);
    }

    [[nodiscard]] Ex<proto::FileId> stage_path_(std::string_view path) {
        if (path.empty())
            return proto::FileId{};
        return intern_file_path(path, proto::FileSize{});
    }

    void unstage_(proto::FileId file) noexcept { files_.unstage_path(file); }

    proto::LinkTxRing tx_{};
    Bytes bytes_{};
    FileBytes<Producer> files_{};
};

}
