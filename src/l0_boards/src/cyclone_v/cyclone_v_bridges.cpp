// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/cyclone_v/cyclone_v_bridges.h"

#include <string_view>
#include <utility>

#include "boards/cyclone_v/cyclone_v_programmer.h"
#include "boards/cyclone_v/cyclone_v_windows.h"
#include "hal/board_windows.h"
#include "hal/taken_window.h"
#include "hal/boards_table.h"
#include "infra/prelude.h"
#include "os/delay.h"

namespace mister::boards::cyclone_v {

consteval bool de10_row_matches(Window w, std::string_view name, os::PhysAddr transcribed) {
    const hal::WindowDecl& d = hal::window(hal::kDe10Profile, cyclone_v::id(w));
    return d.id == cyclone_v::id(w)
        && std::string_view(d.region.name) == name
        && d.region.phys == transcribed;
}

static_assert(
    hal::kDe10Profile.windows.size() == cyclone_v::kWindowCount
        && de10_row_matches(Window::FpgaMgr, "fpga-mgr", kFpgaMgrBase)
        && de10_row_matches(Window::FpgaMgrData, "fpga-mgr-data", kFpgaMgrDataBase)
        && de10_row_matches(Window::Sdr, "sdr-ctl", kSdrBase)
        && de10_row_matches(Window::RstMgr, "rstmgr", kRstMgrBase)
        && de10_row_matches(Window::SysMgr, "sysmgr", kSysMgrBase)
        && de10_row_matches(Window::Nic301, "nic301", kNic301Base)
        && de10_row_matches(Window::LwBridge, "lw-bridge", hal::kLwBridgeBase)
        && std::get<hal::PairInWindow>(hal::kDe10Profile.pair).window
            == cyclone_v::id(Window::FpgaMgr)
        && hal::kDe10Profile.lw_window == cyclone_v::id(Window::LwBridge),
    "the DE10 board row disagrees with the Cyclone V window names or bases"
);

Bridges::Bridges(
    hal::TakenWindow<SdrCtl> sdr,
    hal::TakenWindow<RstMgr> rst,
    hal::TakenWindow<SysMgr> sys,
    hal::TakenWindow<Nic301> nic,
    os::IDelay& delay
)
    : sdr_(std::move(sdr)),
      rst_(std::move(rst)),
      sys_(std::move(sys)),
      nic_(std::move(nic)),
      delay_(delay) {}

Ex<Bridges> Bridges::open(hal::BoardWindows& windows, os::IDelay& delay) {
    auto sdr = windows.take<SdrCtl>(cyclone_v::id(Window::Sdr));
    if (!sdr)
        return std::unexpected(sdr.error());
    auto rst = windows.take<RstMgr>(cyclone_v::id(Window::RstMgr));
    if (!rst)
        return std::unexpected(rst.error());
    auto sys = windows.take<SysMgr>(cyclone_v::id(Window::SysMgr));
    if (!sys)
        return std::unexpected(sys.error());
    auto nic = windows.take<Nic301>(cyclone_v::id(Window::Nic301));
    if (!nic)
        return std::unexpected(nic.error());
    return Bridges(std::move(*sdr), std::move(*rst), std::move(*sys), std::move(*nic), delay);
}

void Bridges::apply(std::span<const BridgeStep> steps) const {
    for (const BridgeStep& step : steps) {
        switch (step.block) {
            case BridgeBlock::Sdr: {
                hal::RegisterWindow<SdrCtl>::Transaction t(sdr_.regs);
                sdr_.regs.write(SdrCtl::Reg::FpgaPortRst, hal::RegWord{step.value});
                break;
            }
            case BridgeBlock::RstMgr: {
                hal::RegisterWindow<RstMgr>::Transaction t(rst_.regs);
                rst_.regs.write(RstMgr::Reg::BrgModReset, hal::RegWord{step.value});
                break;
            }
            case BridgeBlock::SysMgr: {
                hal::RegisterWindow<SysMgr>::Transaction t(sys_.regs);
                sys_.regs.write(SysMgr::Reg::FpgaIntfGrpModule, hal::RegWord{step.value});
                break;
            }
            case BridgeBlock::Nic301: {
                hal::RegisterWindow<Nic301>::Transaction t(nic_.regs);
                nic_.regs.write(Nic301::Reg::Remap, hal::RegWord{step.value});
                break;
            }
        }
    }
}

Ex<void> Bridges::pre_program() {
    TASTY_SEAT_BODY(Bridges);
    apply(kDisableSequence);
    return {};
}

Ex<void> Bridges::post_program(const hal::EntryVerdict&) {
    TASTY_SEAT_BODY(Bridges);
    apply(kEnableSequence);
    delay_.sleep_for(kShellBirthReset);
    return {};
}

Ex<void> Bridges::request_board_reset() {
    TASTY_SEAT_BODY(Bridges);
    hal::RegisterWindow<RstMgr>::Transaction t(rst_.regs);
    rst_.regs.write(RstMgr::Reg::Ctrl, hal::RegWord{RstMgr::kResetRequest});
    return {};
}

}
