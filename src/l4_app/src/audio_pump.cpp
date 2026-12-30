// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/audio_pump.h"
#include "infra/span_cut.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "app/stream_io.h"
#include "app/recents/ui_write_lane.h"
#include "app/video_stager.h"
#include "infra/byte_view.h"
#include "infra/message_sum.h"
#include "svc/card_dirs.h"
#include "svc/read_bounded.h"

namespace mister::app {

namespace {

constexpr proto::FileSize kFilterCfgReadCap{1023};

[[nodiscard]] std::string config_rel(std::string_view core, std::string_view suffix) {
    std::string rel;
    rel.reserve(svc::kConfigDir.size() + 1 + core.size() + suffix.size());
    rel.append(svc::kConfigDir);
    rel.push_back('/');
    rel.append(core);
    rel.append(suffix);
    return rel;
}

}

std::vector<std::byte> AudioPump::read_config_(std::string_view rel, proto::FileSize cap) const {
    if (writes_) {
        const auto armed = writes_->peek(rel);
        if (!armed)
            return {};
        if (!armed->empty()) {
            const std::span<const std::byte> kept = infra::affine::first(
                *armed,
                cap.min(proto::FileSize::of(*armed))
            );
            return std::vector<std::byte>(kept.begin(), kept.end());
        }
    }
    auto open = stream_open(vfs_, rel);
    if (!open)
        return {};
    auto bytes = svc::read_bounded(*open->f, cap.file_word<std::uint64_t>());
    if (!bytes)
        return {};
    return *bytes;
}

void AudioPump::write_(std::string_view rel, std::span<const std::byte> bytes) noexcept {
    if (writes_)
        (void)writes_->arm(rel, bytes);
}

void AudioPump::set_mute(bool on, VideoStager& wire) noexcept {
    model_.set_mute(on);
    finish_master_act_(wire);
}

void AudioPump::set_attenuation(proto::Attenuation a, VideoStager& wire) noexcept {
    model_.set_attenuation(a);
    finish_master_act_(wire);
}

void AudioPump::nudge(proto::VolumeStep step, VideoStager& wire) noexcept {
    model_.nudge(step);
    finish_master_act_(wire);
}

void AudioPump::toggle_mute(VideoStager& wire) noexcept {
    model_.toggle_mute();
    finish_master_act_(wire);
}

void AudioPump::finish_master_act_(VideoStager& wire) noexcept {
    note_change_();
    master_acted_ = true;
    stage_volume_(wire);
}

void AudioPump::stage_volume_(VideoStager& wire) noexcept {

    const StagedFrame::AudVol frame{model_.send_volume()};
    const auto bound = wire.bound_core();
    if (!bound)
        return;
    (void)wire.stage(infra::make<StagedFrame>(frame), bound->gen);
}

void AudioPump::load_for_core(
    std::string_view core,
    bool front_end,
    std::string_view afilter_default
) {
    model_ = svc::AudioService::create();
    words_ = svc::FilterWireImage{};
    push_ = AfilterPushForm::Byte;
    core_.assign(core);
    filter_name_.clear();
    front_end_ = front_end;
    runtime_gens_ = {};
    save_owed_ = false;
    master_acted_ = false;
    save_at_.reset();

    bool enabled = false;
    std::string name;
    const std::vector<std::byte> cfg = read_config_(
        config_rel(core, "_afilter.cfg"),
        kFilterCfgReadCap
    );
    if (!cfg.empty() && cfg[0] <= std::byte{1}) {
        enabled = cfg[0] != std::byte{0};

        std::size_t end = 1;
        while (end < cfg.size() && cfg[end] != std::byte{0})
            ++end;
        name.assign(infra::as_text(std::span<const std::byte>(cfg).subspan(1, end - 1)));
    } else if (!afilter_default.empty()) {
        enabled = true;
        name.assign(afilter_default);
    }

    const std::vector<std::byte> volume = read_config_(
        svc::card_rel({svc::kConfigDir, "Volume.dat"}),
        proto::FileSize{1}
    );
    if (!volume.empty())
        model_.load_volume(svc::VolumeByte{std::to_integer<std::uint8_t>(volume[0])});
    if (!front_end) {
        const std::vector<std::byte> corevol = read_config_(
            config_rel(core, "_volume.cfg"),
            proto::FileSize{1}
        );
        if (!corevol.empty())
            model_.load_core_volume(svc::CoreVolume{std::to_integer<std::uint8_t>(corevol[0])});
    }

    model_.load_filter_enable(enabled);
    filter_name_.assign(name);
    reload_filter_file_(enabled);
}

void AudioPump::reload_filter_file_(bool enabled) noexcept {
    words_ = svc::FilterWireImage{};
    push_ = AfilterPushForm::Byte;
    if (!enabled || filter_name_.empty())
        return;
    const auto read = parser_.parse(vfs_, filter_name_);
    if (read && read->opened) {
        if (read->parse) {
            push_ = AfilterPushForm::Stream;
            words_ = *read->parse;
        } else {
            push_ = AfilterPushForm::Withheld;
        }
    }
}

void AudioPump::set_filter_enabled(bool on, VideoStager& wire) noexcept {
    model_.set_filter_enabled(on);
    reload_filter_file_(on);
    save_filter_cfg_();
    stage_filter_push_(wire);
}

void AudioPump::set_filter(std::string_view name, VideoStager& wire) noexcept {
    filter_name_.assign(name);
    reload_filter_file_(model_.filter_enable() == svc::AfilterEnable::On);
    save_filter_cfg_();
    stage_filter_push_(wire);
}

void AudioPump::step_filter(svc::FileStep step, VideoStager& wire) {
    const std::string next = svc::FilterFiles{svc::kAudioFilterDir}.step(vfs_, filter_name(), step);
    set_filter(next, wire);
}

std::string AudioPump::filter_picker_start() const {
    return svc::FilterFiles{svc::kAudioFilterDir}.picker_start(vfs_, filter_name());
}

bool AudioPump::filter_dir_present() const {
    return vfs_.probe().dir_exists(svc::kAudioFilterDir);
}

void AudioPump::step_core_volume(proto::VolumeStep step, VideoStager& wire) noexcept {
    model_.step_core_volume(step);
    note_change_();
    if (model_.has_boost() || model_.has_filter()) {
        stage_filter_push_(wire);
    } else {
        stage_volume_(wire);
    }
}

void AudioPump::save_filter_cfg_() noexcept {
    if (core_.empty())
        return;

    constexpr std::size_t kFilterCfgBytes = 1024;
    std::array<std::byte, kFilterCfgBytes> cfg{};
    cfg[0] = model_.filter_enable() == svc::AfilterEnable::On ? std::byte{1} : std::byte{0};

    const std::string_view name = filter_name_;
    const std::size_t room = cfg.size() - 1 - 1;
    const std::span<const std::byte> tail = infra::text_bytes(name.substr(0, room));
    std::copy(tail.begin(), tail.end(), cfg.begin() + 1);
    write_(config_rel(core_, "_afilter.cfg"), cfg);
}

void AudioPump::stage_filter_push_(VideoStager& wire) noexcept {
    StagedFrame::AfilterPush frame{};
    frame.push = push_;
    frame.lead.if_set = model_.lead_with_boost();
    frame.lead.if_clear = model_.lead_without_boost();
    const std::span<const hal::LinkWord> words = words_.words();
    frame.count = words_.count;
    for (std::size_t i = 0; i < words.size(); ++i)
        frame.words[i] = words[i];
    const auto bound = wire.bound_core();
    if (!bound)
        return;
    if (!wire.stage(infra::make<StagedFrame>(frame), bound->gen))
        return;
    const proto::StageGen gen = wire.staged_generation();
    std::size_t free_slot = runtime_gens_.size();
    for (std::size_t i = 0; i < runtime_gens_.size(); ++i) {
        if (!runtime_gens_[i].is_set()) {
            free_slot = i;
            break;
        }
    }

    runtime_gens_[free_slot < runtime_gens_.size() ? free_slot : 0] = gen;
}

void AudioPump::on_runtime_probe_reply(proto::ReplyWord r, proto::StageGen gen) noexcept {
    for (std::size_t i = 0; i < runtime_gens_.size(); ++i)
        if (runtime_gens_[i].is_set() && runtime_gens_[i] == gen) {
            runtime_gens_[i] = {};
            break;
        }
    model_.accept_probe_reply(r, front_end_);
}

bool AudioPump::owns_runtime(proto::StageGen gen) const noexcept {
    for (const proto::StageGen mine : runtime_gens_)
        if (mine.is_set() && mine == gen)
            return true;
    return false;
}

StagedFrame::AudioTail AudioPump::tail(bool front_end) const noexcept {
    (void)front_end;
    StagedFrame::AudioTail t{};
    t.push = push_;
    t.lead.if_set = model_.lead_with_boost();
    t.lead.if_clear = model_.lead_without_boost();
    t.audvol.if_set = model_.audvol_with_filter();
    t.audvol.if_clear = model_.audvol_without_filter();
    const std::span<const hal::LinkWord> words = words_.words();
    t.count = words_.count;
    for (std::size_t i = 0; i < words.size(); ++i)
        t.words[i] = words[i];
    return t;
}

void AudioPump::on_probe_reply(proto::ReplyWord r, bool front_end) noexcept {
    model_.accept_probe_reply(r, front_end);
    (void)model_.settle_after_probe();
}

void AudioPump::tick(os::RawMonotonicClock::time_point now) noexcept {
    if (!save_owed_)
        return;
    if (!save_at_) {
        save_at_ = now + std::chrono::seconds{1};
        return;
    }
    if (now < *save_at_)
        return;
    save_owed_ = false;
    save_at_.reset();

    const std::array<std::byte, 1> vol{std::byte{model_.volume_byte()}};
    write_(svc::card_rel({svc::kConfigDir, "Volume.dat"}), vol);
    if (core_.empty())
        return;
    const std::array<std::byte, 1> corevol{std::byte{model_.core_volume_byte()}};
    write_(config_rel(core_, "_volume.cfg"), corevol);
}

}
