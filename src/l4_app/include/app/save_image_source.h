// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "svc/blank_save.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/block_geometry.h"
#include "proto/image_source.h"
#include "proto/media_access.h"
#include "svc/slot_path.h"

namespace mister::app {

class SaveImageSource final : public proto::IImageSource {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr unsigned kSlots = proto::kAnnounceableSlots;

    [[nodiscard]] static constexpr bool holds(proto::SlotIndex slot) noexcept {
        return slot.below<kSlots>();
    }

    enum class Attach : std::uint8_t { Detached, Attaching, Attached, Detaching };

    [[nodiscard]] bool bind(
        proto::SlotIndex slot,
        std::string_view path,
        bool manual = false,
        const svc::BlankSaveSpec& blank = {}
    ) noexcept;
    std::string_view path_of(proto::SlotIndex slot) const;

    [[nodiscard]] bool manual(proto::SlotIndex slot) const noexcept;

    void owe_close(proto::SlotIndex slot) noexcept;
    [[nodiscard]] bool close_owed(proto::SlotIndex slot) const noexcept;

    void unbind_all();

    proto::SlotAttributes attributes(proto::SlotIndex slot) const override;

    bool fill_blank(
        proto::SlotIndex slot,
        proto::Lba lba,
        std::span<std::uint8_t> window
    ) const override;

    void note_track_shape(proto::SlotIndex slot, proto::TrackShape shape) noexcept override;
    void note_media_access(proto::SlotIndex slot, proto::MediaAccess access) noexcept override;
    void note_attached(proto::SlotIndex slot, bool exists, proto::FileSize size) noexcept override;
    void note_detached(proto::SlotIndex slot) noexcept override;

    proto::FileSize size_of(proto::SlotIndex slot) const;

    [[nodiscard]] bool exists(proto::SlotIndex slot) const noexcept;

    [[nodiscard]] Attach attach_state(proto::SlotIndex slot) const noexcept;

    void mark(proto::SlotIndex slot, Attach state) noexcept;

    [[nodiscard]] std::span<const std::byte> order(proto::SlotIndex slot) const noexcept;

private:
    struct Binding {
        svc::SlotPathText path{};
        bool exists = false;
        proto::FileSize size{};
        proto::TrackShape track{};
        proto::MediaAccess access = proto::MediaAccess::ReadWrite;
        Attach attach = Attach::Detached;
        bool manual = false;
        bool close_owed = false;
        svc::BlankSaveSpec blank{};
    };

    infra::OptRef<Binding> find(proto::SlotIndex slot);
    infra::OptRef<const Binding> find(proto::SlotIndex slot) const;

    infra::IndexedArray<Binding, kSlots, proto::SlotIndex> bindings_{};
};

}
