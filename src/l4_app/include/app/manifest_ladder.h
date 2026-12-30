// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "app/echo_rate.h"
#include "app/echo_wait.h"
#include "app/load_ladder.h"
#include "app/load_window_map.h"
#include "app/path_text.h"
#include "app/rung.h"
#include "app/rung_host.h"
#include "cores/manifest_stager.h"
#include "cores/payload_pieces.h"
#include "hal/fpga_aperture.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_main.h"

namespace mister::app {

class ManifestLadder final : public Rung {
    TASTY_SEAT_RESIDENT(Main);

public:
    enum class Pc : std::uint8_t { Next, Window, Send, Echo, Over };

    static constexpr EchoRate kCopyEcho{std::chrono::seconds{2}, std::chrono::seconds{2}};

    static constexpr EchoRate kStill{std::chrono::seconds{5}, {}};

    struct Host {
        IRungHost& owner;
        const FileTxLevelCell& level;
        const ILoadWindowMap<seat_owner::Main>& map;
        hal::FpgaAperture aperture;
        os::RawMonotonicClock::time_point now{};
    };

    ManifestLadder(std::unique_ptr<cores::IManifestStager> stager, PathText rel) noexcept
        : acts_(std::move(stager)),
          rel_(rel) {}

    [[nodiscard]] Pass step(Host& h);

    [[nodiscard]] bool wants_pass(
        const LinkTxChannel<SeatTag::Main>& inbox,
        const FileTxLevelCell& level
    ) const noexcept override;
    [[nodiscard]] Rung::Pass step(const RungEdges& edges, IRungHost& owner) override;

    [[nodiscard]] Pc pc() const noexcept { return pc_; }

    [[nodiscard]] std::string_view error() const noexcept { return acts_->error(); }

    [[nodiscard]] cores::ManifestCounts counts() const noexcept { return acts_->counts(); }

    [[nodiscard]] Errc failure() const noexcept { return failure_; }

private:
    [[nodiscard]] Pass next_(Host& h);
    [[nodiscard]] Pass window_(Host& h, const cores::StageWindow& w);
    [[nodiscard]] Pass rung_(Host& h);
    [[nodiscard]] Pass send_(Host& h);
    [[nodiscard]] Pass send_length_(Host& h);
    [[nodiscard]] Ex<void> open_run_(Host& h);
    [[nodiscard]] Pass echo_(Host& h);
    [[nodiscard]] Pass fail_(Errc why) noexcept;
    void refuse_window_(Host& h, Errc why) noexcept;

    std::unique_ptr<cores::IManifestStager> acts_;
    PathText rel_;
    Pc pc_ = Pc::Next;
    std::optional<LoadLadder> load_{};
    std::optional<cores::SendBracket> bracket_{};
    std::optional<cores::PayloadPieces> run_{};

    struct Mark {
        proto::FileSize sent{};
        std::size_t in_flight = 0;
        friend bool operator==(const Mark&, const Mark&) = default;
    };

    Mark mark_{};

    EchoWait echo_wait_{};
    Errc failure_ = Errc::io;
};

}
