// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "app/replay/replay_stage.h"
#include "cores/tas/movie_codec.h"
#include "cores/tas/movie_lines.h"
#include "infra/seat.h"

namespace mister::svc {
class IFile;
}

namespace mister::app::replay {

class ScanStage final : public IReplayStage {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] Stage level() const noexcept override;
    [[nodiscard]] Step enter(Ctx ctx) noexcept override;
    [[nodiscard]] Step tick(Ctx ctx) noexcept override;
    [[nodiscard]] Step stop(Ctx ctx) noexcept override;

private:
    class Log {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        void reset() noexcept { *this = Log{}; }

        [[nodiscard]] std::optional<PlayRefusal> on_line(
            Ctx ctx,
            const cores::tas::MovieLines::Line& line
        ) noexcept;

        [[nodiscard]] bool begun() const noexcept { return begun_; }

    private:
        [[nodiscard]] std::optional<PlayRefusal> scan_line_(
            Ctx ctx,
            const cores::tas::MovieLines::Line& line
        ) noexcept;
        static void note_frame_(
            ReplayPlay::ScannedMovie& scan,
            std::uint32_t f,
            const cores::tas::MovieFrame& fr
        ) noexcept;

        bool begun_ = false;
        bool done_ = false;
    };

    [[nodiscard]] Step read_lines_(Ctx ctx) noexcept;
    [[nodiscard]] Step finish_scan_(Ctx ctx) noexcept;

    std::unique_ptr<svc::IFile> file_{};
    proto::FileSize file_size_{};
    proto::FileOffset off_{};
    Log log_{};

    cores::tas::MovieLines lines_{};
};

}
