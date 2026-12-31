// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hal/types.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/filter_files.h"
#include "svc/video/built_filter_set.h"
#include "svc/video/filter_set.h"
#include "svc/video/filter_store.h"
#include "svc/video/gamma_curve.h"
#include "svc/video/scaler_slot_mode.h"
#include "svc/video/shadow_mask.h"
#include "svc/video/video_preset.h"
#include "svc/video/video_timing.h"
#include "svc/video/video_wire_emit.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::app {

class PreludeComposer;
class VideoStager;

class VideoFilterDesk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class GammaState : std::uint8_t { Unsupported, Off, On };

    enum class FilterDir : std::uint8_t { Video, Gamma, ShadowMask, Preset };

    using VFilter = svc::video::VFilter;
    using MaskMode = svc::video::ShadowMaskMode;
    using FileStep = svc::FileStep;

    [[nodiscard]] static std::string_view mask_label(MaskMode m) noexcept {
        return svc::video::label(m);
    }

    struct CoreCaps {
        proto::ReplyWord gamma{};
        proto::ReplyWord shadow{};
    };

    struct Wiring {
        const svc::Vfs& vfs;
        infra::OptRef<recents::UiWriteLane> writes{};
    };

    struct LoadInputs {
        std::string_view core{};
        svc::video::ScalerSeeds seeds{};
        std::string_view preset_default{};
        std::string_view shmask_default{};
        svc::video::ShadowMaskMode shmask_mode_default = svc::video::ShadowMaskMode::None;
        bool direct_video = false;
    };

    explicit VideoFilterDesk(Wiring w) noexcept : w_(std::move(w)) {}

    VideoFilterDesk(const VideoFilterDesk&) = delete;
    VideoFilterDesk& operator=(const VideoFilterDesk&) = delete;

    [[nodiscard]] bool available() const noexcept { return loaded_; }

    [[nodiscard]] bool direct_video() const noexcept { return in_.direct_video; }

    [[nodiscard]] svc::video::ScalerSlotMode slot_mode(svc::video::VFilter f) const noexcept;
    [[nodiscard]] std::string_view slot_file(svc::video::VFilter f) const noexcept;

    [[nodiscard]] svc::video::ScalerSlotMode filter_mode() const noexcept {
        return slot_mode(svc::video::VFilter::Horz);
    }

    [[nodiscard]] GammaState gamma_state() const noexcept;

    [[nodiscard]] std::string_view gamma_curve() const noexcept {
        return model_.gamma.curve.view();
    }

    [[nodiscard]] std::optional<svc::video::ShadowMaskMode> mask_mode() const noexcept;

    [[nodiscard]] std::string_view mask_file() const noexcept { return model_.mask.file.view(); }

    [[nodiscard]] bool dir_present(FilterDir dir) const noexcept;

    [[nodiscard]] std::string_view last_preset() const noexcept { return last_preset_.view(); }

    [[nodiscard]] static svc::FilterFiles files_of(FilterDir dir) noexcept;
    [[nodiscard]] std::string picker_start(FilterDir dir, std::string_view current) const;

    [[nodiscard]] std::string preset_picker_start() const;

    void toggle_slot(svc::video::VFilter f) noexcept;
    void set_slot_file(svc::video::VFilter f, std::string_view rel) noexcept;
    void step_slot_file(svc::video::VFilter f, svc::FileStep step);
    void toggle_gamma() noexcept;
    void set_gamma_curve(std::string_view rel) noexcept;
    void step_gamma_curve(svc::FileStep step);
    void step_mask_mode(svc::FileStep step) noexcept;
    void set_mask_file(std::string_view rel) noexcept;
    void step_mask_file(svc::FileStep step);
    void load_preset(std::string_view path);
    void reset_to_defaults();

    [[nodiscard]] std::unique_ptr<svc::video::FilterSet> load(const LoadInputs& in);

    void reseed(const LoadInputs& in);

    void note_caps(const CoreCaps& caps) noexcept { caps_ = caps; }

    void service(VideoStager& wire, PreludeComposer& composer) noexcept;

    void on_output_height(svc::video::OutputLines lines) noexcept;

    void abandon() noexcept;

    void on_load_edge() noexcept;

private:
    enum class Cfg : std::uint8_t { Scaler, Gamma, Mask };

    enum class CfgSource : std::uint8_t { Card, Absent };

    struct TableJob {
        svc::video::TableOp op{};
        std::vector<hal::LinkWord> words{};
        bool started = false;

        [[nodiscard]] bool done() const noexcept { return started && words.empty(); }
    };

    void take_inputs_(const LoadInputs& in);
    [[nodiscard]] std::string cfg_rel_(Cfg c) const;

    [[nodiscard]] std::vector<std::byte> read_cfg_(Cfg c) const;

    [[nodiscard]] std::optional<std::string> read_text_(std::string_view rel) const;
    void save_(Cfg c) noexcept;
    void arm_(std::string_view rel, std::span<const std::byte> bytes) noexcept;

    [[nodiscard]] svc::video::BuiltFilterSet compose_(CfgSource source);
    void owe_all_() noexcept;

    void service_gamma_() noexcept;
    void service_mask_() noexcept;
    void drain_tables_(VideoStager& wire) noexcept;
    [[nodiscard]] bool queued_(svc::video::TableOp op) const noexcept;
    void queue_(svc::video::TableOp op, std::span<const hal::LinkWord> words);

    Wiring w_;
    svc::video::VideoFilterModel model_{};

    struct Inputs {
        std::string core{};
        svc::video::ScalerSlots<std::string> seeds{};
        std::string preset_default{};
        std::string shmask_default{};
        svc::video::ShadowMaskMode shmask_mode_default = svc::video::ShadowMaskMode::None;
        bool direct_video = false;
    };

    Inputs in_{};
    FixedStr<svc::video::kScalerNameCap, StrFit::Clip> last_preset_{};
    svc::video::OutputLines height_{};
    svc::video::GammaCfg last_gamma_{};
    CoreCaps caps_{};
    bool scaler_owed_ = false;
    bool gamma_owed_ = false;
    bool mask_owed_ = false;
    bool loaded_ = false;
    std::deque<TableJob> tables_{};
};

}
