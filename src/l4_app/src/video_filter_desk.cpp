// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/video_filter_desk.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include "app/prelude_composer.h"
#include "app/recents/ui_write_lane.h"
#include "app/staged_frame.h"
#include "app/video_wire.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "svc/card_dirs.h"
#include "svc/read_bounded.h"
#include "svc/video/built_filter_set.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr proto::FileSize kTextCap{1024u * 1024u};

[[nodiscard]] std::string_view dir_name(VideoFilterDesk::FilterDir dir) noexcept {
    switch (dir) {
        case VideoFilterDesk::FilterDir::Video:
            return svc::kVideoFilterDir;
        case VideoFilterDesk::FilterDir::Gamma:
            return svc::kGammaDir;
        case VideoFilterDesk::FilterDir::ShadowMask:
            return svc::kShadowMaskDir;
        case VideoFilterDesk::FilterDir::Preset:
            return svc::kPresetDir;
    }
    return svc::kVideoFilterDir;
}

[[nodiscard]] svc::video::TableWordCount table_limit(svc::video::TableOp op) noexcept {
    return svc::video::kTableOps[infra::ordinal(op)].limit;
}

[[nodiscard]] std::string preset_path(std::string_view name) {
    std::string path = svc::card_rel({svc::kPresetDir, name});
    constexpr std::string_view kIni = ".ini";
    if (!infra::iends_with(path, kIni))
        path.append(kIni);
    return path;
}

}

svc::video::ScalerSlotMode VideoFilterDesk::slot_mode(svc::video::VFilter f) const noexcept {
    return model_.scaler[svc::video::ScalerSlotIndex::of(f)].mode;
}

std::string_view VideoFilterDesk::slot_file(svc::video::VFilter f) const noexcept {
    return model_.scaler[svc::video::ScalerSlotIndex::of(f)].name.view();
}

VideoFilterDesk::GammaState VideoFilterDesk::gamma_state() const noexcept {
    if (!w_.composer.gamma_cap().nonzero())
        return GammaState::Unsupported;
    return model_.gamma.enabled ? GammaState::On : GammaState::Off;
}

std::optional<svc::video::ShadowMaskMode> VideoFilterDesk::mask_mode() const noexcept {
    if (!w_.composer.shadow_cap().nonzero())
        return std::nullopt;
    return model_.mask.mode;
}

bool VideoFilterDesk::dir_present(FilterDir dir) const noexcept {
    return w_.vfs.probe().dir_exists(dir_name(dir));
}

svc::FilterFiles VideoFilterDesk::files_of(FilterDir dir) noexcept {
    return svc::FilterFiles{dir_name(dir)};
}

std::string VideoFilterDesk::picker_start(FilterDir dir, std::string_view current) const {
    return files_of(dir).picker_start(w_.vfs, current);
}

std::string VideoFilterDesk::preset_picker_start() const {
    const std::string_view last = last_preset();
    if (!last.empty() && w_.vfs.probe().file_exists(last))
        return std::string{last};
    return std::string{svc::kPresetDir};
}

void VideoFilterDesk::toggle_slot(svc::video::VFilter f) noexcept {
    TASTY_SEAT_BODY(VideoFilterDesk);
    svc::video::ScalerSlot& s = model_.scaler[svc::video::ScalerSlotIndex::of(f)];
    s.mode = s.mode.enabled() ? svc::video::ScalerSlotMode::off()
                              : svc::video::ScalerSlotMode::from_file();
    save_(Cfg::Scaler);
    scaler_owed_ = true;
}

void VideoFilterDesk::set_slot_file(svc::video::VFilter f, std::string_view rel) noexcept {
    TASTY_SEAT_BODY(VideoFilterDesk);
    (void)model_.scaler[svc::video::ScalerSlotIndex::of(f)].name.assign(rel);
    save_(Cfg::Scaler);
    scaler_owed_ = true;
}

void VideoFilterDesk::step_slot_file(svc::video::VFilter f, svc::FileStep step) {
    const std::string next = svc::FilterFiles{svc::kVideoFilterDir}
                                 .step(w_.vfs, slot_file(f), step);
    set_slot_file(f, next);
}

void VideoFilterDesk::toggle_gamma() noexcept {
    TASTY_SEAT_BODY(VideoFilterDesk);
    model_.gamma.enabled = !model_.gamma.enabled;
    save_(Cfg::Gamma);
    gamma_owed_ = true;
}

void VideoFilterDesk::set_gamma_curve(std::string_view rel) noexcept {
    TASTY_SEAT_BODY(VideoFilterDesk);
    (void)model_.gamma.curve.assign(rel);
    save_(Cfg::Gamma);
    gamma_owed_ = true;
}

void VideoFilterDesk::step_gamma_curve(svc::FileStep step) {
    const std::string next = svc::FilterFiles{svc::kGammaDir}.step(w_.vfs, gamma_curve(), step);
    set_gamma_curve(next);
}

void VideoFilterDesk::step_mask_mode(svc::FileStep step) noexcept {
    TASTY_SEAT_BODY(VideoFilterDesk);
    model_.mask.mode = step == svc::FileStep::Next ? svc::video::next(model_.mask.mode)
                                                   : svc::video::prev(model_.mask.mode);
    save_(Cfg::Mask);
    mask_owed_ = true;
}

void VideoFilterDesk::set_mask_file(std::string_view rel) noexcept {
    TASTY_SEAT_BODY(VideoFilterDesk);
    (void)model_.mask.file.assign(rel);
    save_(Cfg::Mask);
    mask_owed_ = true;
}

void VideoFilterDesk::step_mask_file(svc::FileStep step) {
    const std::string next = svc::FilterFiles{svc::kShadowMaskDir}.step(w_.vfs, mask_file(), step);
    set_mask_file(next);
}

void VideoFilterDesk::load_preset(std::string_view path) {
    TASTY_SEAT_BODY(VideoFilterDesk);
    (void)last_preset_.assign(path);
    std::optional<std::vector<char>> text = read_text_(path);
    if (!text)
        return;
    const svc::video::PresetResult r = svc::video::apply_video_preset(
        std::span<char>(*text),
        model_
    );
    model_ = r.model;
    if (r.touched.scaler) {
        save_(Cfg::Scaler);
        scaler_owed_ = true;
    }
    if (r.touched.gamma) {
        save_(Cfg::Gamma);
        gamma_owed_ = true;
    }
    if (r.touched.mask) {
        save_(Cfg::Mask);
        mask_owed_ = true;
    }
}

void VideoFilterDesk::reset_to_defaults() {
    TASTY_SEAT_BODY(VideoFilterDesk);
    if (!in_.core.empty()) {
        for (const Cfg c : {Cfg::Gamma, Cfg::Scaler, Cfg::Mask})
            arm_(cfg_rel_(c), std::span<const std::byte>{});
    }
    (void)compose_(CfgSource::Absent);
    owe_all_();
}

void VideoFilterDesk::take_inputs_(const LoadInputs& in) {
    in_.core.assign(in.core);
    for (const svc::video::ScalerSlotIndex slot : svc::video::kScalerSlotOrder)
        in_.seeds[slot].assign(in.seeds[slot]);
    in_.preset_default.assign(in.preset_default);
    in_.shmask_default.assign(in.shmask_default);
    in_.shmask_mode_default = in.shmask_mode_default;
    in_.direct_video = in.direct_video;
}

std::unique_ptr<svc::video::FilterSet> VideoFilterDesk::load(const LoadInputs& in) {
    TASTY_SEAT_BODY(VideoFilterDesk);
    take_inputs_(in);

    tables_.clear();
    svc::video::BuiltFilterSet built = compose_(CfgSource::Card);
    last_gamma_ = svc::video::GammaCfg{};

    scaler_owed_ = false;
    gamma_owed_ = true;
    mask_owed_ = true;
    loaded_ = true;
    return std::move(built.set);
}

void VideoFilterDesk::reseed(const LoadInputs& in) {
    TASTY_SEAT_BODY(VideoFilterDesk);
    if (!loaded_)
        return;
    take_inputs_(in);
    (void)compose_(CfgSource::Card);
    owe_all_();
}

svc::video::BuiltFilterSet VideoFilterDesk::compose_(CfgSource source) {
    const bool card = source == CfgSource::Card;
    svc::video::VideoFilterModel m{};

    if (!in_.preset_default.empty()) {
        if (std::optional<std::vector<char>> text = read_text_(preset_path(in_.preset_default)))
            m = svc::video::apply_video_preset(std::span<char>(*text), m).model;
    }

    if (card) {
        const std::vector<std::byte> blob = read_cfg_(Cfg::Gamma);
        if (const auto g = svc::video::decode_gamma_cfg(blob))
            m.gamma = *g;
    }

    {
        const std::vector<std::byte> blob = card ? read_cfg_(Cfg::Scaler)
                                                 : std::vector<std::byte>{};
        svc::video::ScalerSeeds seeds{};
        for (const svc::video::ScalerSlotIndex slot : svc::video::kScalerSlotOrder)
            seeds[slot] = in_.seeds[slot];
        m.scaler = svc::video::decode_scaler_cfg(blob, seeds, m.scaler);
    }
    svc::video::BuiltFilterSet built = svc::video::build_filter_set(w_.vfs, m.scaler);
    for (const svc::video::ScalerSlotIndex slot : svc::video::kScalerSlotOrder) {
        if (built.parsed[slot])
            continue;
        m.scaler[slot] = svc::video::ScalerSlot{};
        built.set->slots[slot].mode = svc::video::ScalerSlotMode::off();
    }

    std::optional<svc::video::ShadowMaskCfg> mask{};
    if (card) {
        const std::vector<std::byte> blob = read_cfg_(Cfg::Mask);
        mask = svc::video::decode_shadow_mask_cfg(blob);
    }
    if (mask) {
        m.mask = *mask;
    } else if (!in_.shmask_default.empty()) {
        (void)m.mask.file.assign(in_.shmask_default);
        m.mask.mode = in_.shmask_mode_default;
    }

    model_ = m;
    return built;
}

void VideoFilterDesk::owe_all_() noexcept {
    scaler_owed_ = true;
    gamma_owed_ = true;
    mask_owed_ = true;
}

void VideoFilterDesk::service() noexcept {
    TASTY_SEAT_BODY(VideoFilterDesk);
    if (!loaded_ || !w_.composer.idle() || !w_.wire.may_stage())
        return;
    if (scaler_owed_) {

        svc::video::BuiltFilterSet built = svc::video::build_filter_set(w_.vfs, model_.scaler);
        if (w_.composer.restream(std::move(built.set)))
            scaler_owed_ = false;
        return;
    }
    service_gamma_();
    service_mask_();
    drain_tables_();
}

void VideoFilterDesk::service_gamma_() noexcept {
    if (!gamma_owed_)
        return;
    if (queued_(svc::video::TableOp::GammaCurve) || queued_(svc::video::TableOp::GammaEnable))
        return;
    gamma_owed_ = false;
    if (gamma_state() == GammaState::Unsupported || model_.gamma == last_gamma_)
        return;
    last_gamma_ = model_.gamma;
    if (model_.gamma.curve.empty())
        return;
    std::optional<std::vector<char>> text = read_text_(
        svc::card_rel({svc::kGammaDir, model_.gamma.curve.view()})
    );
    if (!text)
        return;
    const svc::video::GammaCurve curve = svc::video::parse_gamma_curve(std::span<char>(*text));
    queue_(svc::video::TableOp::GammaCurve, curve.words());
    const std::array<hal::LinkWord, 1> enable{
        model_.gamma.enabled ? hal::LinkWord{1} : hal::LinkWord{0}
    };
    queue_(svc::video::TableOp::GammaEnable, enable);
}

void VideoFilterDesk::service_mask_() noexcept {
    if (!mask_owed_ || queued_(svc::video::TableOp::ShadowMask))
        return;
    mask_owed_ = false;
    std::vector<hal::LinkWord> words{
        svc::video::shadow_mask_flag(svc::video::ShadowMaskMode::None)
    };
    const svc::video::ShadowMaskMode mode = model_.mask.mode;
    if (mode != svc::video::ShadowMaskMode::None && !model_.mask.file.empty()) {
        std::optional<std::vector<char>> text = read_text_(
            svc::card_rel({svc::kShadowMaskDir, model_.mask.file.view()})
        );
        if (text) {
            if (const auto image = svc::video::parse_shadow_mask(std::span<char>(*text), height_)) {
                const std::span<const hal::LinkWord> lut = image->words();
                words.insert(words.end(), lut.begin(), lut.end());
                words.push_back(svc::video::shadow_mask_flag(mode));
            }
        }
    }
    queue_(svc::video::TableOp::ShadowMask, words);
}

void VideoFilterDesk::drain_tables_() noexcept {
    const auto bound = w_.wire.bound_core();
    if (!bound)
        return;
    while (!tables_.empty() && w_.wire.may_stage()) {
        TableJob& job = tables_.front();
        const std::span<const hal::LinkWord> cut = table_limit(job.op).cut(job.words);
        StagedFrame::TableChunk t{};
        t.op = job.op;
        t.count = FrameWordCount::of_cut(cut);
        std::ranges::copy(cut, t.w.begin());
        if (!w_.wire.stage(infra::make<StagedFrame>(t), bound->gen))
            return;
        job.words.erase(job.words.begin(), job.words.begin() + std::ssize(cut));
        job.started = true;
        if (job.done())
            tables_.pop_front();
    }
}

bool VideoFilterDesk::queued_(svc::video::TableOp op) const noexcept {
    return std::any_of(tables_.begin(), tables_.end(), [op](const TableJob& j) {
        return j.op == op;
    });
}

void VideoFilterDesk::queue_(svc::video::TableOp op, std::span<const hal::LinkWord> words) {
    tables_.push_back(TableJob{.op = op, .words = {words.begin(), words.end()}});
}

void VideoFilterDesk::on_output_height(svc::video::OutputLines lines) noexcept {
    if (lines == height_)
        return;
    height_ = lines;
    mask_owed_ = true;
}

void VideoFilterDesk::abandon() noexcept {
    scaler_owed_ = false;
    gamma_owed_ = false;
    mask_owed_ = false;
    tables_.clear();
}

void VideoFilterDesk::on_load_edge() noexcept {
    abandon();
    loaded_ = false;
}

std::string VideoFilterDesk::cfg_rel_(Cfg c) const {
    std::string rel = svc::card_rel({svc::kConfigDir, in_.core});
    switch (c) {
        case Cfg::Scaler:
            rel.append("_scaler.cfg");
            break;
        case Cfg::Gamma:
            rel.append("_gamma.cfg");
            break;
        case Cfg::Mask:
            rel.append("_shmask.cfg");
            break;
    }
    return rel;
}

std::vector<std::byte> VideoFilterDesk::read_cfg_(Cfg c) const {
    const std::string rel = cfg_rel_(c);
    if (w_.writes && w_.writes->pending(rel)) {
        const auto armed = w_.writes->peek(rel);
        if (!armed)
            return {};
        return std::vector<std::byte>(armed->begin(), armed->end());
    }
    const proto::FileSize cap{
        c == Cfg::Scaler ? sizeof(svc::video::ScalerCfgBlob) : sizeof(svc::video::NamedCfgRecord)
    };
    auto bytes = svc::read_bounded(w_.vfs, rel, cap);
    if (!bytes)
        return {};
    return std::move(*bytes);
}

std::optional<std::vector<char>> VideoFilterDesk::read_text_(std::string_view rel) const {
    auto bytes = svc::read_bounded(w_.vfs, rel, kTextCap);
    if (!bytes || bytes->empty())
        return std::nullopt;
    std::vector<char> text(bytes->size() + 1, '\0');
    std::memcpy(text.data(), bytes->data(), bytes->size());
    return text;
}

void VideoFilterDesk::save_(Cfg c) noexcept {
    if (in_.core.empty())
        return;
    switch (c) {
        case Cfg::Scaler: {
            const svc::video::ScalerCfgBlob blob = svc::video::encode_scaler_cfg(model_.scaler);
            arm_(cfg_rel_(c), blob);
            break;
        }
        case Cfg::Gamma: {
            const svc::video::GammaCfgBlob blob = svc::video::encode_gamma_cfg(model_.gamma);
            arm_(cfg_rel_(c), blob);
            break;
        }
        case Cfg::Mask: {
            const svc::video::ShadowMaskCfgBlob blob = svc::video::encode_shadow_mask_cfg(
                model_.mask
            );
            arm_(cfg_rel_(c), blob);
            break;
        }
    }
}

void VideoFilterDesk::arm_(std::string_view rel, std::span<const std::byte> bytes) noexcept {
    if (w_.writes)
        (void)w_.writes->arm(rel, bytes);
}

}
