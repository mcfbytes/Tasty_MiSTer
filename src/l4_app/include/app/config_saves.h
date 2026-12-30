// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/board_ops.h"
#include "app/config_slot_cell.h"
#include "app/event.h"
#include "app/link_rx_channel.h"
#include "app/negotiated_core.h"
#include "app/owner_io.h"
#include "app/ui_request.h"
#include "cores/config_codec.h"
#include "cores/mra/switch_table.h"
#include "cores/types.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/link_event.h"
#include "proto/link_op.h"
#include "proto/status_cell.h"
#include "svc/card_writer.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

enum class SlotLoad : std::uint8_t { NoRole, Refused, Bound };

class ConfigSaves {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Wiring {
        const LinkRxChannel<SeatTag::Main>& rx;
        const svc::Vfs& vfs;
        const proto::StatusCell& status_cell;
        infra::OptRef<ISleeper> sleeper;
        ConfigSlotCell& config_slot;
    };

    explicit ConfigSaves(const Wiring& w) noexcept;
    ConfigSaves(const ConfigSaves&) = delete;
    ConfigSaves& operator=(const ConfigSaves&) = delete;

    void on(
        const UiRequest::SaveConfig& req,
        const UiRequest::Head& head,
        const NegotiatedCore& core,
        OwnerIo& io
    );
    void on(
        const UiRequest::SaveDips& req,
        const UiRequest::Head& head,
        const NegotiatedCore& core,
        OwnerIo& io
    ) noexcept;
    void on(
        const UiRequest::SaveCoreConfig& req,
        const UiRequest::Head& head,
        const NegotiatedCore& core,
        OwnerIo& io
    ) noexcept;

    void on(
        const UiRequest::ResetCoreDefaults& req,
        const UiRequest::Head& head,
        const NegotiatedCore& core,
        OwnerIo& io
    );

    [[nodiscard]] SlotLoad load_slot(
        cores::ConfigSlot slot,
        CorrelationTag tag,
        const NegotiatedCore& core,
        OwnerIo& io
    );

    void on_save_bytes(
        const proto::LinkEvent::SaveBytes& e,
        const NegotiatedCore& core,
        OwnerIo& io
    );

    void on_slot_value(
        const proto::LinkEvent::SaveBytes& e,
        const NegotiatedCore& core,
        OwnerIo& io
    );

    void publish_slot_previews(const NegotiatedCore& core);

    [[nodiscard]] std::string slot_rel(cores::ConfigSlot slot, const NegotiatedCore& core) const;

    void order_save_upload_(OwnerIo& io) noexcept;
    [[nodiscard]] bool order_save_ask(
        proto::SaveKind kind,
        CorrelationTag tag,
        OwnerIo& io,
        bool gating = false
    ) noexcept;

private:
    struct DipDefaults {
        cores::mra::SwitchTable table{};
        std::string rel{};
    };

    [[nodiscard]] Ex<std::optional<DipDefaults>> dip_defaults_(const NegotiatedCore& core) const;

    [[nodiscard]] bool push_dip_defaults_(
        const cores::mra::SwitchTable& table,
        OwnerIo& io
    ) noexcept;
    static void publish_save_verdict_(bool ok, CorrelationTag tag, OwnerIo& io) noexcept;
    [[nodiscard]] bool write_durably_(
        std::string_view rel,
        std::span<const std::byte> bytes,
        OwnerIo& io
    );

    [[nodiscard]] std::vector<std::uint8_t> read_slot_(std::string_view rel) const;
    [[nodiscard]] bool order_slot_bind_(
        std::string_view rel,
        const NegotiatedCore& core,
        OwnerIo& io
    );

    [[nodiscard]] static Ex<proto::FileId> intern_value_(
        std::span<const std::byte> value,
        OwnerIo& io
    );
    [[nodiscard]] static infra::OptRef<const cores::IConfigCodec> codec_(
        const NegotiatedCore& core
    ) noexcept;

    const LinkRxChannel<SeatTag::Main>& rx_;
    const svc::Vfs& vfs_;
    svc::CardWriter card_;
    const proto::StatusCell& status_cell_;
    infra::OptRef<ISleeper> sleeper_;
    cores::ConfigSlot slot_save_slot_{};
    ConfigSlotTable preview_scratch_{};
    ConfigSlotCell& config_slot_cell_;
};

}
