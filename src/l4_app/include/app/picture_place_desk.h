// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hal/types.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/video/picture_place.h"
#include "svc/video/scaling_policy.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::app {

class PreludeComposer;
class VideoStager;

class PicturePlaceDesk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Ended : std::uint8_t { Kept, Canceled };

    struct Wiring {
        const svc::Vfs& vfs;

        const svc::video::PlaceReportCell& reports;
        infra::OptRef<recents::UiWriteLane> writes{};
    };

    struct LoadInputs {
        std::string_view core{};
        std::string_view home{};
        std::string_view shared_folder{};
    };

    explicit PicturePlaceDesk(Wiring w) noexcept : w_(std::move(w)) {}

    PicturePlaceDesk(const PicturePlaceDesk&) = delete;
    PicturePlaceDesk& operator=(const PicturePlaceDesk&) = delete;

    [[nodiscard]] bool available() const noexcept { return stage_ == Stage::Ready; }

    [[nodiscard]] bool adjusting() const noexcept { return adjusting_; }

    [[nodiscard]] bool toggle() noexcept;

    void keep() noexcept;

    void cancel() noexcept;

    [[nodiscard]] bool ending_owed() const noexcept { return ended_.has_value(); }

    [[nodiscard]] std::optional<Ended> take_ending() noexcept {
        return std::exchange(ended_, std::nullopt);
    }

    [[nodiscard]] svc::video::PlacePoll poll() const noexcept;

    void on_load_edge(bool places) noexcept;

    void load(const LoadInputs& in);

    void on_geometry_edge() noexcept;

    void service(VideoStager& wire, const PreludeComposer& composer);

    void abandon();

private:
    enum class Stage : std::uint8_t { Off, Named, Ready };

    enum class Source : std::uint8_t { None, Shared, Config };

    void take_report_();

    [[nodiscard]] const svc::video::PlaceReport& kept_(
        const svc::video::PlaceReport& next
    ) const noexcept;
    void save_(const svc::video::PlaceReport& report);
    void place_(VideoStager& wire, const PreludeComposer& composer);
    void read_table_();
    [[nodiscard]] std::vector<std::byte> read_config_() const;

    Wiring w_;
    Stage stage_ = Stage::Off;
    bool adjusting_ = false;
    bool keep_owed_ = false;
    bool place_owed_ = false;
    std::optional<Ended> ended_{};
    svc::video::PlaceReportCell::Reader reports_{};
    std::optional<svc::video::PlaceReport> last_{};
    hal::LinkWord placed_{};
    Source source_ = Source::None;
    svc::video::PicturePlaces places_{};
    std::string config_rel_{};
    std::string shared_path_{};
};

}
