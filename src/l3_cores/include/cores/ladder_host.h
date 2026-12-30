// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "cores/mount_status.h"
#include "cores/save_extent.h"
#include "cores/save_load.h"
#include "cores/staged_copy.h"
#include "cores/types.h"
#include "hal/fabric_region.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/link_op.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "svc/disc/disc_geometry.h"
#include "svc/disc/disc_identity.h"
#include "svc/nic_link.h"
#include "svc/types.h"

namespace mister::cores {

inline constexpr std::chrono::nanoseconds kSaveStateHoldBound{20'000'000'000};

inline constexpr std::chrono::nanoseconds kSaveLoadBound = std::chrono::milliseconds{500};

enum class FileTxAnswer : std::uint8_t { Pending, Served, Dropped };

struct WindowPiece {
    std::size_t at = 0;
    std::span<const std::byte> bytes{};
};

class ILadderHost {
public:
    virtual ~ILadderHost() = default;

    [[nodiscard]] virtual bool order(const proto::LinkOp& op) = 0;

    template <class A>
        requires infra::AlternativeOf<A, proto::LinkOp>
    [[nodiscard]] bool order(const A& alt) {
        return order(infra::make<proto::LinkOp>(alt));
    }

    [[nodiscard]] virtual Ex<proto::FileId> intern_bytes(
        std::span<const std::uint8_t> bytes,
        std::string_view ext,
        hal::FabricAddr load_addr
    ) = 0;

    [[nodiscard]] virtual Ex<proto::FileId> intern_piece(
        std::span<const std::uint8_t> bytes,
        std::string_view ext,
        proto::FileSize whole,
        proto::FileOffset at
    ) = 0;

    [[nodiscard]] virtual std::size_t link_in_flight() const noexcept = 0;

    [[nodiscard]] virtual hal::Width link_width() const noexcept = 0;

    [[nodiscard]] virtual FileTxAnswer payload_answer(proto::ActKey16 act) = 0;

    [[nodiscard]] virtual bool order_load_facts(std::span<const std::uint8_t> facts) = 0;

    [[nodiscard]] virtual Ex<proto::FileId> intern_path(
        std::string_view path,
        proto::FileSize size
    ) = 0;

    [[nodiscard]] virtual proto::ActKey next_act() noexcept = 0;

    [[nodiscard]] virtual MountStatus mount_status() = 0;

    [[nodiscard]] virtual bool order_walk(
        proto::IoIndex slot,
        std::string_view path,
        proto::ActKey gen
    ) = 0;

    [[nodiscard]] virtual MountStatus walk_status() = 0;

    [[nodiscard]] virtual bool order_savestates(std::string_view image, proto::ActKey gen) = 0;

    [[nodiscard]] virtual proto::ActKey savestates_answered() = 0;
    [[nodiscard]] virtual SaveExtent save_extent() = 0;

    [[nodiscard]] virtual SaveLoad save_load() { return {}; }

    [[nodiscard]] virtual bool saves_quiet(std::chrono::milliseconds window) {
        (void)window;
        return true;
    }

    [[nodiscard]] virtual bool images_quiet(std::chrono::milliseconds window) {
        (void)window;
        return true;
    }

    [[nodiscard]] virtual std::optional<svc::disc::DiscGeometry> disc_geometry() {
        return svc::disc::DiscGeometry{};
    }

    [[nodiscard]] virtual proto::StatusWord status_word() = 0;

    [[nodiscard]] virtual std::optional<proto::FieldValue> option_choice(OptionTag tag) = 0;

    [[nodiscard]] virtual bool option_greyed(OptionTag tag) {
        (void)tag;
        return false;
    }

    [[nodiscard]] virtual bool fill_window(
        const hal::FabricRegion& row,
        std::span<const WindowPiece> pieces
    ) {
        (void)row;
        (void)pieces;
        return false;
    }

    [[nodiscard]] virtual std::span<const std::byte> config_value(std::span<std::byte> dst) {
        (void)dst;
        return {};
    }

    [[nodiscard]] virtual bool boot_screen() { return true; }

    [[nodiscard]] virtual bool key_held(svc::EvdevCode code) {
        (void)code;
        return false;
    }

    [[nodiscard]] virtual bool start_nic(svc::NicLink link) {
        (void)link;
        return true;
    }

    virtual void reset_share() {}

    virtual void game_identified(std::string_view image, const svc::disc::DiscIdText& serial) {
        (void)image;
        (void)serial;
    }

    [[nodiscard]] virtual bool off_link() const noexcept { return false; }

    struct OffLinkSend {
        std::span<const std::uint8_t> bytes{};
        bool progress = false;
    };

    [[nodiscard]] virtual Ex<proto::FileSize> send_off_link(const OffLinkSend& send) {
        (void)send;
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }

    [[nodiscard]] virtual bool end_off_link() { return true; }

    [[nodiscard]] virtual IStagedCopy* stager() noexcept { return nullptr; }

protected:
    ILadderHost() = default;
    ILadderHost(const ILadderHost&) = default;
    ILadderHost& operator=(const ILadderHost&) = default;
};

}
