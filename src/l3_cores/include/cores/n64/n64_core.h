// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "cores/cheat_engine.h"
#include "cores/core.h"
#include "cores/n64/n64_cheat_engine.h"
#include "cores/n64/n64_file_route.h"
#include "cores/n64/n64_save_layout_key.h"
#include "cores/n64/n64_save_layout_bits.h"
#include "cores/n64/n64_option_view.h"
#include "cores/n64/n64_options.h"
#include "cores/n64dd/n64_ram_save_order.h"
#include "cores/n64/n64_saves.h"
#include "cores/n64/save_rows.h"
#include "cores/stream_load.h"
#include "cores/window_job.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/bit_field.h"
#include "proto/types.h"

namespace mister::cores::n64 {

class N64Core final : public Core, public ICheatEngine, public IStreamLoad, public IWindowSave {
    TASTY_SEAT_RESIDENT(RT);

public:
    N64Core(const CoreProfile& p, const HostServices& h);

    void service_cheat_tick(proto::link::Wire& wire) noexcept override;

    [[nodiscard]] CheatNotice take_notice() noexcept override {
        TASTY_SEAT_BODY(N64Core);
        return cheats_.take_notice();
    }

    static constexpr IoIndex kPifIndex = n64::kPifIndex;
    static constexpr IoIndex kRomIndex = n64::kRomIndex;
    static constexpr IoIndex kGbIndex = n64::kGbIndex;
    static constexpr IoIndex kDdDiskIndex = n64::kDdDiskIndex;
    static constexpr IoIndex kDdIplIndex = n64::kDdIplIndex;

    [[nodiscard]] proto::FileSize bytes_sent() const noexcept { return bytes_sent_; }

    [[nodiscard]] infra::Tally transfers() const noexcept { return transfers_; }

    [[nodiscard]] proto::FioIndexByte last_index() const noexcept { return last_index_; }

    [[nodiscard]] const n64::CheatEngine& cheats() const noexcept { return cheats_; }

    [[nodiscard]] const n64::SaveChannel& saves() const noexcept { return saves_; }

    [[nodiscard]] infra::Tally save_plan_errors() const noexcept { return save_plan_errors_; }

    [[nodiscard]] bool rom_loaded() const noexcept { return loaded_; }

    [[nodiscard]] bool turbo_core() const noexcept { return turbo_core_; }

    [[nodiscard]] infra::Tally facts_refusals() const noexcept { return facts_refusals_; }

    [[nodiscard]] bool disk_bound() const noexcept { return disk_.has_value(); }

    [[nodiscard]] std::string_view disk_path() const noexcept {
        return disk_ ? disk_->disk_path.view() : std::string_view{};
    }

    [[nodiscard]] WindowJobBuild on_osd_open(WindowJobOrder& order) noexcept override;
    [[nodiscard]] WindowJobBuild on_reset_edge(
        const proto::ResetEdge& edge,
        WindowJobOrder& order
    ) noexcept override;
    [[nodiscard]] bool owes_flush(proto::IoIndex index) const noexcept override;
    [[nodiscard]] WindowJobBuild take_flush(
        proto::IoIndex index,
        WindowJobOrder& order
    ) noexcept override;

private:
    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;
    [[nodiscard]] Ex<void> do_reset() override;

    [[nodiscard]] ICheatSink& on_cheat_sink() noexcept override { return cheats_; }

    [[nodiscard]] infra::OptRef<ICheatEngine> on_cheat_engine() noexcept override {
        return infra::OptRef<ICheatEngine>{*this};
    }

    void on_status_changed() noexcept override;

    [[nodiscard]] infra::OptRef<IStreamLoad> on_stream_load() noexcept override {
        return infra::OptRef<IStreamLoad>{*this};
    }

    [[nodiscard]] Ex<proto::SessionParams> stream_opening(const StreamAsk& ask) override;
    void stream_closed(proto::link::Wire& wire, const StreamLoadEnd& end) noexcept override;

    [[nodiscard]] Ex<RowsMoved> on_apply_load_facts(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> facts,
        const FactFiles& files
    ) override;

    void plan_no_saves_(const FactFiles& files);

    [[nodiscard]] infra::OptRef<ISaveChannel> on_save_channel() noexcept override {
        return infra::OptRef<ISaveChannel>{saves_};
    }

    [[nodiscard]] infra::OptRef<IWindowSave> on_window_save() noexcept override {
        return infra::OptRef<IWindowSave>{*this};
    }

    [[nodiscard]] WindowJobBuild order_ram_save_(WindowJobOrder& order) noexcept;

    [[nodiscard]] n64::SaveLayoutBits live_layout_() const noexcept;

    [[nodiscard]] proto::FileSize on_last_tx_bytes() const noexcept override { return bytes_sent_; }

    [[nodiscard]] svc::Crc32 on_last_tx_crc() const noexcept override { return crc32_; }

    [[nodiscard]] n64::Options options_() const noexcept;

    void disable_cheats_(proto::link::Wire& wire) noexcept;

    infra::OptRef<proto::link::CoreSession> session_{};
    bool turbo_core_ = false;
    FixedStr<8, StrFit::Clip> ext_{};

    n64dd::CoreDir core_dir_{};
    FolderName former_dir_{};
    svc::Crc32 crc32_{};
    proto::FileSize bytes_sent_{};
    infra::Tally transfers_{};
    proto::FioIndexByte last_index_{};
    infra::Tally save_plan_errors_{};
    infra::Tally facts_refusals_{};

    std::optional<n64dd::RamSaveOrder> disk_{};
    bool loaded_ = false;
    n64::CheatEngine cheats_;
    n64::SaveChannel saves_;
};

}
