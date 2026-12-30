// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>

#include "infra/byte_count.h"
#include "infra/byte_view.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/block_geometry.h"
#include "proto/door_gen.h"
#include "proto/resident_window.h"
#include "proto/slot_door.h"
#include "proto/types.h"

namespace mister::app {

class DiskPages {
    TASTY_SEAT_RESIDENT(Io);

public:
    struct Key {
        proto::SlotIndex slot{};
        proto::DoorGen gen{};
        proto::StorageSeq attach{};
        proto::ImageTag tag{};

        [[nodiscard]] static constexpr Key of(
            proto::SlotIndex slot,
            const proto::SlotDoor& door
        ) noexcept {
            return Key{.slot = slot, .gen = door.gen, .attach = door.attach, .tag = door.tag};
        }

        friend constexpr bool operator==(const Key&, const Key&) = default;
    };

    struct PageNo {
        std::uint8_t v = 0;

        [[nodiscard]] constexpr PageNo other() const noexcept {
            return PageNo{static_cast<std::uint8_t>(v == 0 ? 1 : 0)};
        }

        friend constexpr bool operator==(PageNo, PageNo) = default;
    };

    struct Part {
        PageNo page{};
        infra::ByteCount skip{};
        infra::ByteCount len{};

        [[nodiscard]] constexpr bool empty() const noexcept { return len.empty(); }
    };

    struct Found {
        Part part{};
        std::optional<proto::Lba> next{};
        bool ahead = false;
    };

    DiskPages() = default;
    DiskPages(const DiskPages&) = delete;
    DiskPages& operator=(const DiskPages&) = delete;

    [[nodiscard]] std::span<std::byte> claim() noexcept {
        TASTY_SEAT_BODY(DiskPages);
        if (pages_[last_].key)
            last_ = last_.other();
        pages_[last_].key.reset();
        return pages_[last_].bytes;
    }

    [[nodiscard]] std::span<std::byte> current() noexcept { return pages_[last_].bytes; }

    [[nodiscard]] Part head(infra::ByteCount len) const noexcept {
        return Part{
            .page = last_,
            .len = std::min(len, infra::ByteCount{pages_[last_].bytes.size()})
        };
    }

    [[nodiscard]] std::span<const std::byte> bytes_of(const Part& part) const noexcept {
        return part.len.first_in(
            part.skip.past_in(std::span<const std::byte>{pages_[part.page].bytes})
        );
    }

    void keep(const Key& key, proto::Lba base, proto::BlockSize size, bool ahead) noexcept {
        TASTY_SEAT_BODY(DiskPages);
        Page& page = pages_[last_];
        page.key = key;
        page.window = proto::ResidentWindow::image(base, size, proto::ResidentBytes::staging());
        page.ahead = ahead;
    }

    [[nodiscard]] std::optional<Found> find(
        const Key& key,
        const proto::ResidentWindow::Ask& ask
    ) noexcept {
        TASTY_SEAT_BODY(DiskPages);
        using Hit = proto::ResidentWindow::Hit;
        for (const PageNo no : {PageNo{0}, PageNo{1}}) {
            Page& page = pages_[no];
            if (page.key != key)
                continue;
            const Hit hit = page.window.hit(
                ask,
                infra::byte_cast<const std::uint8_t>(std::span<const std::byte>{page.bytes})
            );
            if (hit.is != Hit::Is::Image)
                continue;
            const Found found{
                .part =
                    {.page = no,
                     .skip = page.window.block_size.window_count(ask.run.start - page.window.base),
                     .len = infra::ByteCount{hit.bytes.size()}},
                .next = hit.read_ahead,
                .ahead = page.ahead
            };
            page.ahead = false;
            last_ = no;
            return found;
        }
        return std::nullopt;
    }

    [[nodiscard]] bool holds(
        const Key& key,
        proto::Lba base,
        proto::BlockSize size
    ) const noexcept {
        for (const Page& page : pages_)
            if (page.key == key && page.window.base == base && page.window.block_size == size)
                return true;
        return false;
    }

    void drop(proto::SlotIndex slot) noexcept {
        TASTY_SEAT_BODY(DiskPages);
        for (Page& page : pages_)
            if (page.key && page.key->slot == slot)
                page.key.reset();
    }

    void drop_all() noexcept {
        for (Page& page : pages_)
            page.key.reset();
    }

private:
    struct Page {
        std::optional<Key> key{};
        proto::ResidentWindow window{};
        bool ahead = false;
        std::array<std::byte, proto::kBlockStagingBytes> bytes{};
    };

    infra::IndexedArray<Page, 2, PageNo> pages_{};
    PageNo last_{};
};

}
