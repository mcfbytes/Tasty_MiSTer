// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/cyclone_v/cyclone_v_programmer.h"
#include "boards/cyclone_v/cyclone_v_windows.h"

#include "hal/axi.h"
#include "hal/board_windows.h"
#include "hal/register_window.h"
#include "hal/taken_window.h"
#include "hal/boards_table.h"

#include <algorithm>
#include <array>
#include <span>
#include <utility>

#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/prelude.h"

namespace mister::boards::cyclone_v {
namespace {

enum : unsigned {
    kDetailObservedShift = 8,
    kObservedExtShift = 4,
    kExtPortaMask = 0xF,
};

constexpr std::size_t kBurstBytes = FpgaMgrData::kBurstWords * sizeof(std::uint32_t);

enum class LoadStage : std::uint32_t {
    ResetPhase = 1,
    CfgPhase = 2,
    ConfigError = 3,
    ConfigDone = 4,
    DclkEnter = 5,
    InitPhase = 6,
    DclkExit = 7,
    UserMode = 8,
};

constexpr std::uint32_t detail_of(LoadStage stage, std::uint32_t observed) noexcept {
    return static_cast<std::uint32_t>(stage) | (observed << kDetailObservedShift);
}

using FieldValue = hal::RegField<std::uint32_t>::Value;

constexpr hal::RegField<std::uint32_t> kExtPortaField{0, kExtPortaMask};
constexpr hal::RegField<std::uint32_t> kObservedExtField{kObservedExtShift, kExtPortaMask};

constexpr std::uint32_t observed_of(FpgaMgrMode mode, hal::RegWord ext) noexcept {
    return kObservedExtField.set(
        FpgaMgr::kStatModeField.set(0u, {to_bits(mode)}),
        kExtPortaField.get(ext)
    );
}

constexpr std::array kReportedModes{
    FpgaMgrMode::Off,
    FpgaMgrMode::Reset,
    FpgaMgrMode::Cfg,
    FpgaMgrMode::Init,
    FpgaMgrMode::User
};

constexpr FpgaMgrMode mode_of(hal::RegWord stat) noexcept {
    const FieldValue code = FpgaMgr::kStatModeField.get(stat);
    for (const FpgaMgrMode m : kReportedModes)
        if (code == FieldValue{to_bits(m)})
            return m;
    return FpgaMgrMode::Unknown;
}

}

Programmer::Programmer(
    hal::TakenWindow<FpgaMgr> mgr,
    hal::TakenWindow<FpgaMgrData> data,
    hal::FpgaMemory handoff
)
    : mgr_(std::move(mgr)),
      data_(std::move(data)),
      page_(std::move(handoff)) {}

Ex<Programmer> Programmer::open(hal::BoardWindows& windows) {

    auto mgr = windows.take<FpgaMgr>(cyclone_v::id(cyclone_v::Window::FpgaMgr));
    if (!mgr)
        return std::unexpected(mgr.error());
    auto data = windows.take<FpgaMgrData>(cyclone_v::id(cyclone_v::Window::FpgaMgrData));
    if (!data)
        return std::unexpected(data.error());
    auto hand = hal::FpgaMemory::map(kHandoffPage);
    if (!hand)
        return std::unexpected(hand.error());
    return Programmer(std::move(*mgr), std::move(*data), std::move(*hand));
}

void Programmer::ctrl_update(FpgaCtrl clear, FpgaCtrl set) const {
    hal::RegisterWindow<FpgaMgr>::Transaction t(mgr_.regs);
    const FpgaCtrl next = FpgaCtrl::of(mgr_.regs.read(FpgaMgr::Reg::Ctrl)).without(clear).with(set);
    mgr_.regs.write(FpgaMgr::Reg::Ctrl, next.register_word());
}

void Programmer::set_cd_ratio(CdRatio ratio) const {
    ctrl_update(FpgaCtrl{kCtrlCdRatioField.word_mask()}, cd_ratio_field(ratio));
}

FpgaMgrMode Programmer::mode() const {
    return mode_of(mgr_.regs.read(FpgaMgr::Reg::Stat));
}

hal::RegWord Programmer::ext_porta() const {
    return mgr_.regs.read(FpgaMgr::Reg::GpioExtPorta);
}

void Programmer::dclk_arm_(std::uint32_t count) const {
    hal::RegisterWindow<FpgaMgr>::Transaction t(mgr_.regs);

    if (mgr_.regs.read(FpgaMgr::Reg::DclkStat).any()) {
        mgr_.regs.write(FpgaMgr::Reg::DclkStat, hal::RegWord{FpgaMgr::kDclkStatDone});
    }
    mgr_.regs.write(FpgaMgr::Reg::DclkCnt, hal::RegWord{count});
}

bool Programmer::dclk_done_() const {
    if (!mgr_.regs.read(FpgaMgr::Reg::DclkStat).any())
        return false;
    mgr_.regs.write(FpgaMgr::Reg::DclkStat, hal::RegWord{FpgaMgr::kDclkStatDone});
    return true;
}

bool Programmer::rung_done_() const {
    switch (step_) {
        case StepPc::Idle:
            return true;
        case StepPc::ResetWait:
            return mode() == FpgaMgrMode::Reset;
        case StepPc::CfgWait:
            return mode() == FpgaMgrMode::Cfg;
        case StepPc::DclkEnterWait:
        case StepPc::DclkExitWait:
            return dclk_done_();
        case StepPc::InitWait: {

            const FpgaMgrMode m = mode();
            return m == FpgaMgrMode::Init || m == FpgaMgrMode::User;
        }
        case StepPc::UserWait:
            return mode() == FpgaMgrMode::User;
    }
    return true;
}

Programmer::Awaited Programmer::await_(std::uint32_t polls) const {
    hal::RegisterWindow<FpgaMgr>::Transaction t(mgr_.regs);
    while (polls != 0u) {
        --polls;
        if (rung_done_())
            return {true, polls};
    }
    return {false, 0u};
}

Ex<bool> Programmer::program_begin() {
    TASTY_SEAT_BODY(Programmer);

    close_stream_();
    tail_seen_ = false;
    step_ = StepPc::Idle;

    const FieldValue msel = FpgaMgr::kStatMselField.get(mgr_.regs.read(FpgaMgr::Reg::Stat));
    const bool wide = FpgaMgr::kMselWideField.test(msel);
    ctrl_update(wide ? kCtrlNone : kCtrlCfgWdth, wide ? kCtrlCfgWdth : kCtrlNone);
    if (const auto ratio = cd_ratio_of(msel))
        set_cd_ratio(*ratio);

    ctrl_update(kCtrlNce, kCtrlNone);
    ctrl_update(kCtrlNone, kCtrlEn);
    ctrl_update(kCtrlNone, kCtrlNConfigPull);
    step_ = StepPc::ResetWait;
    return program_step();
}

void Programmer::open_stream_() noexcept {
    hal::detail::regs_fence();
    stream_open_ = true;
}

void Programmer::close_stream_() noexcept {
    if (!stream_open_)
        return;
    hal::detail::regs_fence();
    stream_open_ = false;
}

Programmer::~Programmer() {
    close_stream_();
}

void Programmer::program_write(std::span<const std::byte> image) const {

    constexpr std::size_t kWord = sizeof(std::uint32_t);
    while (image.size() >= kBurstBytes) {
        for (std::size_t k = 0; k < FpgaMgrData::kBurstWords; ++k) {
            data_.regs.write(
                static_cast<FpgaMgrData::Reg>(static_cast<std::uint32_t>(k * kWord)),
                hal::RegWord{infra::load_le<std::uint32_t>(image.first<kWord>())}
            );
            image = image.subspan(kWord);
        }
    }
    while (image.size() >= kWord) {
        data_.regs.write(
            FpgaMgrData::Reg::Data,
            hal::RegWord{infra::load_le<std::uint32_t>(image.first<kWord>())}
        );
        image = image.subspan(kWord);
    }
    if (!image.empty()) {

        std::array<std::byte, kWord> tail{};
        std::ranges::copy(image, tail.begin());
        const auto word = infra::load_le<std::uint32_t>(std::span<const std::byte, kWord>(tail));
        data_.regs.write(FpgaMgrData::Reg::Data, hal::RegWord{word});
    }
}

Ex<void> Programmer::poll_config_done() const {

    if (stream_open_) {
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 1});
    }
    constexpr hal::RegWord kMask{FpgaMgr::kMonNs | FpgaMgr::kMonCd};

    hal::RegWord reg{};
    std::uint32_t i = 0;
    {
        hal::RegisterWindow<FpgaMgr>::Transaction t(mgr_.regs);
        for (; i < FpgaMgr::kTimeoutCount; ++i) {
            reg = mgr_.regs.read(FpgaMgr::Reg::GpioExtPorta);
            if (!reg.intersects(kMask))
                break;
            if (reg.intersects(kMask))
                break;
        }
    }

    if (!reg.intersects(kMask)) {
        return std::unexpected(
            Error{
                Errc::core_load,
                ERR_SITE(),
                detail_of(LoadStage::ConfigError, observed_of(mode(), reg))
            }
        );
    }
    if (i == FpgaMgr::kTimeoutCount) {
        return std::unexpected(
            Error{
                Errc::timeout,
                ERR_SITE(),
                detail_of(LoadStage::ConfigDone, observed_of(mode(), reg))
            }
        );
    }

    ctrl_update(kCtrlAxiCfgEn, kCtrlNone);
    return {};
}

Ex<bool> Programmer::program_step() {
    TASTY_SEAT_BODY(Programmer);

    Awaited a{true, FpgaMgr::kPollsPerPass};
    for (;;) {
        switch (step_) {
            case StepPc::Idle:
                return true;
            case StepPc::ResetWait:
                a = await_(a.left);
                if (!a.hit)
                    return false;
                ctrl_update(kCtrlNConfigPull, kCtrlNone);
                step_ = StepPc::CfgWait;
                break;
            case StepPc::CfgWait:
                a = await_(a.left);
                if (!a.hit)
                    return false;
                {

                    hal::RegisterWindow<FpgaMgr>::Transaction t(mgr_.regs);
                    mgr_.regs.write(FpgaMgr::Reg::GpioPortaEoi, hal::RegWord{FpgaMgr::kEoiAll});
                }
                ctrl_update(kCtrlNone, kCtrlAxiCfgEn);
                open_stream_();
                step_ = StepPc::Idle;
                return true;
            case StepPc::DclkEnterWait:
                a = await_(a.left);
                if (!a.hit)
                    return false;
                step_ = StepPc::InitWait;
                break;
            case StepPc::InitWait:
                a = await_(a.left);
                if (!a.hit)
                    return false;
                dclk_arm_(FpgaMgr::kDclkExitInit);
                step_ = StepPc::DclkExitWait;
                break;
            case StepPc::DclkExitWait:
                a = await_(a.left);
                if (!a.hit)
                    return false;
                step_ = StepPc::UserWait;
                break;
            case StepPc::UserWait:
                a = await_(a.left);
                if (!a.hit)
                    return false;

                ctrl_update(kCtrlEn, kCtrlNone);
                step_ = StepPc::Idle;
                return true;
        }
    }
}

std::uint32_t Programmer::pending_stage() noexcept {
    TASTY_SEAT_BODY(Programmer);
    switch (step_) {
        case StepPc::Idle:
            return 0;
        case StepPc::ResetWait:
            return detail_of(LoadStage::ResetPhase, to_bits(mode()));
        case StepPc::CfgWait:
            return detail_of(LoadStage::CfgPhase, to_bits(mode()));
        case StepPc::DclkEnterWait:
            return detail_of(LoadStage::DclkEnter, observed_of(mode(), ext_porta()));
        case StepPc::InitWait:
            return detail_of(LoadStage::InitPhase, observed_of(mode(), ext_porta()));
        case StepPc::DclkExitWait:
            return detail_of(LoadStage::DclkExit, 0);
        case StepPc::UserWait:
            return detail_of(LoadStage::UserMode, to_bits(mode()));
    }
    return 0;
}

Programmer::Programmer(Programmer&& o) noexcept
    : mgr_(std::move(o.mgr_)),
      data_(std::move(o.data_)),
      page_(std::move(o.page_)) {
    if (o.stream_open_ || o.step_ != StepPc::Idle) {
        fatal(Error{Errc::bridge_state, ERR_SITE(), 0}, "Programmer: move mid-program");
    }
}

Ex<void> Programmer::program_chunk(std::span<const std::byte> chunk) {
    TASTY_SEAT_BODY(Programmer);
    if (!stream_open_) {
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    if (chunk.empty())
        return {};

    if (!infra::is_aligned(chunk.data(), hal::kWordAlign)) {
        close_stream_();
        return std::unexpected(
            Error{
                Errc::bad_format,
                ERR_SITE(),
                static_cast<std::uint32_t>(infra::misalignment(chunk.data(), hal::kWordAlign))
            }
        );
    }

    if (tail_seen_) {
        close_stream_();
        return std::unexpected(
            Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(chunk.size())}
        );
    }
    program_write(chunk);
    tail_seen_ = (chunk.size() % kBurstBytes) != 0u;
    return {};
}

Ex<bool> Programmer::program_end() {
    TASTY_SEAT_BODY(Programmer);
    if (!stream_open_) {
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    }
    close_stream_();
    tail_seen_ = false;
    if (auto r = poll_config_done(); !r)
        return std::unexpected(r.error());
    dclk_arm_(FpgaMgr::kDclkEnterInit);
    step_ = StepPc::DclkEnterWait;
    return program_step();
}

bool Programmer::programmed() const {
    TASTY_SEAT_BODY(Programmer);
    if (!mgr_.regs.read(FpgaMgr::Reg::GpioExtPorta).intersects(hal::RegWord{FpgaMgr::kMonId})) {
        return false;
    }

    if (!mgr_.regs.read(FpgaMgr::Reg::GpioExtPorta).intersects(hal::RegWord{FpgaMgr::kMonId})) {
        return false;
    }
    return mode() == FpgaMgrMode::User;
}

static_assert(
    hal::board_by_id(hal::BoardId::De10Nano).program.geometry()->quantum.value()
        == hal::QuantumBytes{32u}
    && hal::board_by_id(hal::BoardId::De10Nano).program.geometry()->align.value()
        == hal::AlignBytes{4u}
);

}
