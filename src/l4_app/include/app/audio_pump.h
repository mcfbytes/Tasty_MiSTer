// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/staged_frame.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "proto/types.h"
#include "svc/afilter_parser.h"
#include "svc/audio_service.h"
#include "svc/filter_files.h"
#include "svc/filter_wire_image.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::app {

class VideoStager;

class AudioPump {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using CoreVolume = svc::CoreVolume;
    using FilterEnable = svc::AfilterEnable;

    AudioPump(const svc::Vfs& vfs, infra::OptRef<app::recents::UiWriteLane> writes) noexcept
        : vfs_(vfs),
          writes_(writes) {}

    void set_mute(bool on, VideoStager& wire) noexcept;
    void set_attenuation(proto::Attenuation a, VideoStager& wire) noexcept;
    void nudge(proto::VolumeStep step, VideoStager& wire) noexcept;
    void toggle_mute(VideoStager& wire) noexcept;

    [[nodiscard]] bool master_acted() const noexcept { return master_acted_; }

    [[nodiscard]] bool take_master_act() noexcept { return std::exchange(master_acted_, false); }

    void step_core_volume(proto::VolumeStep step, VideoStager& wire) noexcept;

    [[nodiscard]] svc::AfilterEnable filter_enable() const noexcept {
        return model_.filter_enable();
    }

    [[nodiscard]] bool filter_answered() const noexcept {
        return filter_enable() != svc::AfilterEnable::Unsupported;
    }

    [[nodiscard]] std::string_view filter_name() const noexcept { return filter_name_; }

    void set_filter_enabled(bool on, VideoStager& wire) noexcept;
    void set_filter(std::string_view name, VideoStager& wire) noexcept;

    void step_filter(svc::FileStep step, VideoStager& wire);

    [[nodiscard]] std::string filter_picker_start() const;

    [[nodiscard]] bool filter_dir_present() const;

    void on_runtime_probe_reply(proto::ReplyWord r, proto::StageGen gen) noexcept;

    [[nodiscard]] bool owns_runtime(proto::StageGen gen) const noexcept;

    void load_for_core(std::string_view core, bool front_end, std::string_view afilter_default);

    [[nodiscard]] StagedFrame::AudioTail tail(bool front_end) const noexcept;

    void on_probe_reply(proto::ReplyWord r, bool front_end) noexcept;

    void tick(os::RawMonotonicClock::time_point now) noexcept;

    [[nodiscard]] const svc::AudioService& model() const noexcept { return model_; }

    [[nodiscard]] svc::AudioService& model() noexcept { return model_; }

private:
    void note_change_() noexcept { save_owed_ = true; }

    void finish_master_act_(VideoStager& wire) noexcept;

    void stage_volume_(VideoStager& wire) noexcept;

    void stage_filter_push_(VideoStager& wire) noexcept;

    void reload_filter_file_(bool enabled) noexcept;

    void save_filter_cfg_() noexcept;

    void write_(std::string_view rel, std::span<const std::byte> bytes) noexcept;

    [[nodiscard]] std::vector<std::byte> read_config_(
        std::string_view rel,
        proto::FileSize cap
    ) const;

    const svc::Vfs& vfs_;
    infra::OptRef<app::recents::UiWriteLane> writes_;
    svc::AfilterParser parser_{};
    svc::AudioService model_{svc::AudioService::create()};

    svc::FilterWireImage words_{};
    AfilterPushForm push_ = AfilterPushForm::Byte;

    std::string core_{};

    std::string filter_name_{};

    bool front_end_ = false;

    std::array<proto::StageGen, 4> runtime_gens_{};

    bool save_owed_ = false;
    bool master_acted_ = false;
    std::optional<os::RawMonotonicClock::time_point> save_at_{};
};

}
