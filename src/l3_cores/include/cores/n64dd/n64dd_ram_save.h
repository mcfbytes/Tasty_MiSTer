// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include "cores/core_window.h"
#include "cores/n64dd/n64_ram_save_order.h"
#include "cores/n64dd/n64dd_disk_map.h"
#include "cores/n64dd/n64dd_geometry.h"
#include "cores/n64dd/n64dd_system_area.h"
#include "cores/window_job.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "svc/file.h"
#include "svc/slot_path.h"
#include "svc/vfs.h"

namespace mister::cores::n64dd {

[[nodiscard]] std::optional<svc::SlotPathText> ram_save_path(
    std::string_view disk_path,
    std::string_view core_dir
) noexcept;

inline constexpr std::uint32_t kFlatBlocks = 2u * kTracksPerHead * 2u;

class RamSaveJob final : public IWindowJob {
    TASTY_SEAT_RESIDENT(Io);

public:
    static constexpr proto::FileSize kStepBytes{256u * 1024u};

    RamSaveJob(
        hal::FabricAddr load_addr,
        std::string_view disk_path,
        std::string_view core_dir
    ) noexcept;

    [[nodiscard]] hal::FabricAddr window_addr() const noexcept override;
    [[nodiscard]] std::uint32_t window_len() const noexcept override;
    [[nodiscard]] Ex<bool> step(ICoreWindow& window, const svc::Vfs& vfs) override;

    [[nodiscard]] bool wrote() const noexcept { return wrote_; }

    [[nodiscard]] bool matched() const noexcept { return matched_; }

    [[nodiscard]] infra::Tally markers_cleared() const noexcept { return cleared_; }

private:
    enum class Phase : std::uint8_t { Open, Compare, Write, Clear, Done };

    struct Work {
        SystemArea area{};
        DiskMap map{};
        std::bitset<kFlatBlocks> dirty{};
        svc::SlotPathText ram_path{};
        std::unique_ptr<svc::IFile> in{};
        std::unique_ptr<svc::IFile> out{};
        std::array<std::byte, kStepBytes.file_word<std::size_t>()> image;
        std::array<std::byte, kStepBytes.file_word<std::size_t>()> file;
    };

    [[nodiscard]] Ex<void> open_(ICoreWindow& window, const svc::Vfs& vfs);
    [[nodiscard]] Ex<void> gather_(ICoreWindow& window, proto::FileOffset at, std::size_t n);
    [[nodiscard]] Ex<void> compare_step_(ICoreWindow& window);
    [[nodiscard]] Ex<void> write_step_(ICoreWindow& window, const svc::Vfs& vfs);
    [[nodiscard]] Ex<void> clear_(ICoreWindow& window);

    hal::FabricAddr addr_;
    svc::SlotPathText disk_path_{};
    CoreDir core_dir_{};
    bool path_ok_ = false;
    Phase phase_ = Phase::Open;
    proto::FileOffset off_{};
    proto::FileSize total_{};
    infra::Tally cleared_{};
    bool wrote_ = false;
    bool matched_ = false;
    std::unique_ptr<Work> work_{};
};

[[nodiscard]] std::unique_ptr<IWindowJob> build_ram_save_job(const WindowJobOrder& order) noexcept;

extern const WindowJobBuild kRamSaveKind;

}
