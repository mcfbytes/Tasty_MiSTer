// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <variant>

#include "infra/message_sum.h"
#include "infra/seat.h"
#include "proto/slot_attributes.h"
#include "proto/types.h"

namespace mister::proto {

struct SaveSlotRule {
    TASTY_SEAT_EXEMPT(component);

    FileSize size{};
    bool growable = false;
    bool deferred_create = false;

    struct Discard {
        friend constexpr bool operator==(Discard, Discard) = default;
    };

    struct Create {
        std::uint32_t len = 0;
        friend constexpr bool operator==(Create, Create) = default;
    };

    struct Write {
        FileOffset offset{};
        std::uint32_t len = 0;
        friend constexpr bool operator==(Write, Write) = default;
    };

    struct Plan {

        enum class Act : std::uint8_t { Discard, Create, Write, kCount };
        using Arm = std::variant<Discard, Create, Write>;
        static_assert(
            std::variant_size_v<Arm> == infra::ordinal(Act::kCount),
            "SaveSlotRule::Plan: one Act name per arm"
        );
        template <Act K, class T>
        static constexpr bool
            kArmIs = std::is_same_v<std::variant_alternative_t<infra::ordinal(K), Arm>, T>;
        static_assert(
            kArmIs<Act::Discard, Discard>
            && kArmIs<Act::Create, Create>
            && kArmIs<Act::Write, Write>
        );

        Arm arm{Discard{}};

        [[nodiscard]] constexpr Act act() const noexcept { return static_cast<Act>(arm.index()); }

        friend constexpr bool operator==(const Plan&, const Plan&) = default;
    };

    using Act = Plan::Act;

    [[nodiscard]] static constexpr SaveSlotRule at_mount(
        bool exists,
        FileSize extent,
        MountClass mount
    ) noexcept {
        const SlotAttributes attr = SlotAttributes::at_mount(mount, exists);
        return SaveSlotRule{
            .size = exists ? extent : FileSize{},
            .growable = attr.growable,
            .deferred_create = attr.deferred_create
        };
    }

    [[nodiscard]] constexpr Plan plan_write(
        Lba lba,
        BlockSize block_size,
        BlockCount blocks
    ) const noexcept {
        const std::uint32_t sz = block_size.window_bytes(blocks);
        if (deferred_create) {
            if (lba != Lba{})
                return Plan{};
            return Plan{.arm = Create{.len = sz}};
        }

        if (sz == 0 || !block_size.image_reaches(size, lba))
            return Plan{};
        const FileOffset offset = block_size.position_of(lba);
        std::uint32_t len = sz;
        if (!growable) {
            const FileSize rem = offset.remaining_in(size);
            if (rem < FileSize{len})
                len = rem.low_word();
        }
        if (len == 0)
            return Plan{};
        return Plan{.arm = Write{.offset = offset, .len = len}};
    }

    constexpr void created(FileSize extent) noexcept {
        size = extent;
        deferred_create = false;
    }

    constexpr void wrote(FileOffset at, std::uint32_t len) noexcept {
        if (const FileSize end = at + FileSize{len} - kFileStart; end > size)
            size = end;
    }
};

static_assert(
    SaveSlotRule::at_mount(false, FileSize{}, MountClass::Save)
            .plan_write(Lba{0}, BlockSize{1024}, BlockCount{1})
        == SaveSlotRule::Plan{.arm = SaveSlotRule::Create{.len = 1024}},
    "user_io.cpp:3351: a fresh save is created by the first write to LBA 0"
);
static_assert(
    SaveSlotRule::at_mount(false, FileSize{}, MountClass::Save)
            .plan_write(Lba{1}, BlockSize{1024}, BlockCount{1})
            .act()
        == SaveSlotRule::Act::Discard,
    "a write past LBA 0 before the create is dropped"
);
static_assert(
    SaveSlotRule::at_mount(true, FileSize{2048}, MountClass::Save)
            .plan_write(Lba{2}, BlockSize{1024}, BlockCount{1})
            .act()
        == SaveSlotRule::Act::Write,
    "user_io.cpp:3370: `lba <= size`, one block past the end"
);
static_assert(
    SaveSlotRule::at_mount(true, FileSize{2048}, MountClass::Save)
        .plan_write(Lba{3}, BlockSize{1024}, BlockCount{1})
        .act()
    == SaveSlotRule::Act::Discard
);
static_assert(
    SaveSlotRule::at_mount(true, FileSize{1536}, MountClass::Image)
            .plan_write(Lba{1}, BlockSize{1024}, BlockCount{1})
        == SaveSlotRule::
            Plan{.arm = SaveSlotRule::Write{.offset = kFileStart + FileSize{1024}, .len = 512}},
    "user_io.cpp:3376-3380: a no-grow image clamps to the bytes remaining"
);
static_assert(
    SaveSlotRule::at_mount(true, FileSize{2048}, MountClass::Save)
        .plan_write(Lba{1}, BlockSize{1024}, BlockCount{1})
    == SaveSlotRule::Plan{
        .arm = SaveSlotRule::Write{.offset = kFileStart + FileSize{1024}, .len = 1024}
    }
);

}
