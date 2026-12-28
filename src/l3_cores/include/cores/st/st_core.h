// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

#include "cores/config_slots.h"
#include "cores/core.h"
#include "cores/disk_port.h"
#include "cores/mounted_path.h"
#include "cores/option_row_view.h"
#include "cores/option_rows.h"
#include "cores/sector_kick.h"
#include "cores/slot_mount.h"
#include "cores/st/st_config.h"
#include "cores/st/st_config_layout.h"
#include "cores/st/st_ctrl.h"
#include "cores/st/st_option_row.h"
#include "cores/st/st_options.h"
#include "cores/st/st_sysctrl.h"
#include "cores/stream_load.h"
#include "cores/stream_load_host.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/status_word.h"

namespace mister::cores::st {

struct OptionDetail {

    std::uint32_t v = 0;

    [[nodiscard]] static constexpr OptionDetail of(
        proto::FieldValue pick,
        proto::OptionRowIndex index
    ) noexcept {

        return OptionDetail{(pick.v << std::numeric_limits<std::uint8_t>::digits) | index.v};
    }

    [[nodiscard]] constexpr Error refuse(infra::ErrorSite at) const noexcept {
        return Error{Errc::slot_range, at, v};
    }
};

class StCore final : public Core,
                     public ISectorKick,
                     public ISlotMount,
                     public IConfigSlots,
                     public IOptionRows,
                     public IStreamLoad {
    TASTY_SEAT_RESIDENT(RT);

public:
    StCore(const CoreProfile& p, const HostServices& h);

    static constexpr IoIndex kClearIndex{3};

    static constexpr std::uint32_t kClearBytes = 16u * 1024u;

    static constexpr proto::FioWordCount kClearPieceWords{1024};
    static_assert(
        kClearBytes % kClearPieceWords.bytes_at(hal::Width::Word) == 0,
        "the clear is a whole number of pieces"
    );

    static constexpr std::size_t kPathBytes = st_cfg::kPathBytes;
    static constexpr std::size_t kAcsiTargets = StConfig::kAcsiTargets;

    void service_kick(proto::link::Wire& wire) noexcept override;

    [[nodiscard]] MountState mount_slot(
        proto::link::Wire& wire,
        proto::SlotIndex slot,
        std::string_view path
    ) override;

    [[nodiscard]] Ex<void> apply(proto::link::Wire& wire, ConfigBlob value) override;
    [[nodiscard]] std::span<const std::byte> value(
        std::span<std::byte> dst
    ) const noexcept override;

    [[nodiscard]] std::span<const OptionRow> option_rows() const noexcept override {
        TASTY_SEAT_BODY(StCore);
        return profile().option_rows;
    }

    [[nodiscard]] OptionRowView option_view(proto::OptionRowIndex row) noexcept override;
    [[nodiscard]] Ex<void> set_option(
        proto::link::Wire& wire,
        proto::OptionRowIndex row,
        proto::FieldValue choice
    ) override;

    [[nodiscard]] Ex<proto::SessionParams> stream_opening(const StreamAsk& ask) override;
    void stream_closed(proto::link::Wire& wire, const StreamLoadEnd& end) noexcept override;

    [[nodiscard]] Ex<void> set_ext_ctrl(proto::link::Wire& wire, st_ctrl::ExtWord ext);

    [[nodiscard]] st_ctrl::CtrlWord system_ctrl() const noexcept { return cfg_.system_ctrl; }

    [[nodiscard]] st_ctrl::ExtWord ext_ctrl() const noexcept { return cfg_.ext_ctrl; }

    [[nodiscard]] infra::Tally control_pushes() const noexcept { return control_pushes_; }

    [[nodiscard]] infra::Tally cold_resets() const noexcept { return cold_resets_; }

    [[nodiscard]] infra::Tally warm_resets() const noexcept { return warm_resets_; }

    [[nodiscard]] infra::Tally no_tos_refusals() const noexcept { return no_tos_refusals_; }

    [[nodiscard]] std::string_view tos_path() const noexcept { return cfg_.tos_img.view(); }

    [[nodiscard]] std::string_view cart_path() const noexcept { return cart_img_.view(); }

private:
    friend struct StCoreTestAccess;

    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;
    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire& wire,
        IoIndex slot,
        const MountedPath& p
    ) override;
    [[nodiscard]] Ex<RowsMoved> on_apply_load_facts(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> facts,
        const FactFiles& files
    ) override;

    [[nodiscard]] infra::OptRef<ISectorKick> on_sector_kick() noexcept override {
        return infra::OptRef<ISectorKick>{*this};
    }

    [[nodiscard]] infra::OptRef<ISlotMount> on_slot_mount() noexcept override {
        return infra::OptRef<ISlotMount>{*this};
    }

    [[nodiscard]] infra::OptRef<IConfigSlots> on_config_slots() noexcept override {
        return infra::OptRef<IConfigSlots>{*this};
    }

    [[nodiscard]] infra::OptRef<IOptionRows> on_options() noexcept override {
        return infra::OptRef<IOptionRows>{*this};
    }

    [[nodiscard]] infra::OptRef<IStreamLoad> on_stream_load() noexcept override {
        return infra::OptRef<IStreamLoad>{*this};
    }

    [[nodiscard]] proto::FileSize on_last_tx_bytes() const noexcept override {
        return tx_bytes_of(stream_);
    }

    [[nodiscard]] infra::OptRef<IDiskPort> acsi_port_() const noexcept;

    [[nodiscard]] Ex<void> push_control_(proto::link::Wire& wire);
    [[nodiscard]] Ex<void> update_sysctrl_(proto::link::Wire& wire, st_ctrl::CtrlWord ctrl);

    void store_sysctrl_(st_ctrl::CtrlWord ctrl) noexcept;

    [[nodiscard]] Ex<void> insert_disk_(
        proto::link::Wire& wire,
        st_ctrl::StSlot slot,
        std::string_view path
    );

    [[nodiscard]] Ex<void> eject_hdd_(proto::link::Wire& wire, AcsiTarget target);
    [[nodiscard]] Ex<void> eject_all_(proto::link::Wire& wire);
    [[nodiscard]] proto::StatusWord word_(WordId w) const noexcept;
    [[nodiscard]] Ex<void> push_word_(
        proto::link::Wire& wire,
        WordId w,
        const proto::StatusWord& v
    );

    [[nodiscard]] StOptionRow::Facts facts_() const noexcept;
    [[nodiscard]] Ex<void> apply_write_(proto::link::Wire& wire, const StOptionRow::Write& w);

    StConfig cfg_{};

    FixedStr<kPathBytes, StrFit::Clip> cart_img_{};

    struct AcsiBind {
        bool bound = false;
        bool out = false;
    };

    infra::IndexedArray<AcsiBind, kAcsiTargets, AcsiTarget> acsi_{};
    std::array<FixedStr<kPathBytes, StrFit::Clip>, 2> floppy_img_{};
    char view_text_[kOptionTextChars + 1]{};

    StreamLoadHost stream_;

    infra::Tally control_pushes_{};
    infra::Tally cold_resets_{};
    infra::Tally warm_resets_{};
    infra::Tally no_tos_refusals_{};
};

}
