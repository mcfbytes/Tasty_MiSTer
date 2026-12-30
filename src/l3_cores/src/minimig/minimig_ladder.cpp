// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/minimig_ladder.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "cores/minimig/drive_sounds.h"
#include "cores/minimig/io_frame_sink_op.h"
#include "cores/minimig/minimig_fact.h"
#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_core.h"
#include "cores/minimig/minimig_hard_disks.h"
#include "cores/minimig/minimig_ladder_hrtmon.h"
#include "cores/wire_chunk.h"
#include "hal/types.h"
#include "proto/link_op.h"
#include "svc/file.h"
#include "svc/games_home.h"
#include "svc/read_bounded.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::cores::minimig {

namespace {

constexpr hal::LinkWord kResetUser{0x1};
constexpr hal::LinkWord kResetCpu{0x2};
constexpr hal::LinkWord kHaltCpu{0x4};
constexpr hal::LinkWord kRunning{};
constexpr hal::LinkWord kHeld = kHaltCpu.with(kResetCpu);
constexpr hal::LinkWord kHeldInReset = kHeld.with(kResetUser);

constexpr hal::LinkWord kBootVideo{0x0400};
constexpr hal::LinkWord kBootAudio{};
constexpr hal::LinkWord kBootMemory{0x5};

constexpr proto::WideIoIndex kFrameDest = proto::WideIoIndex::of(proto::IoIndex{});

constexpr std::chrono::seconds kAnswerBound{5};

constexpr std::string_view kLogoFile = "MINIMIG.ART";
constexpr std::string_view kBallFile = "MINIMIG.BAL";
constexpr std::string_view kCopperFile = "MINIMIG.COP";
constexpr std::string_view kKeyFile = "ROM.KEY";
constexpr std::string_view kHrtmonFile = "HRTMON.ROM";
constexpr std::string_view kActionReplayFile = "AR5.ROM";
constexpr std::string_view kDriveSoundFile = "drivesounds.bin";

constexpr svc::EvdevCode kKeyForcesNtsc{59};
constexpr svc::EvdevCode kKeyForcesPal{60};

constexpr proto::FileSize kOneMore{1};
constexpr proto::FileSize kConfigReadCap = proto::FileSize{mm_cfg::kImageBytes} + kOneMore;
constexpr proto::FileSize kHrtmonReadCap = hrtmon::kLargestRom + kOneMore;
constexpr proto::FileSize kLargestActionReplay{512u * 1024u};
constexpr proto::FileSize kActionReplayReadCap = kLargestActionReplay + kOneMore;
constexpr proto::FileSize kDriveSoundReadCap = proto::FileSize{kDriveSoundFileMost} + kOneMore;

static_assert(
    MinimigCore::kKickstartSlot.below<kLadderCarrySlots>()
        && MinimigCore::kExtRomSlot.below<kLadderCarrySlots>(),
    "both ROM slots ride the host's carry"
);

}

MinimigLadder::MinimigLadder(const CoreProfile& profile, const LadderContext& ctx)
    : BootLadder(profile, ctx) {
    const std::size_t n = std::min(ctx.slot_paths.size(), paths_.size());
    std::copy_n(ctx.slot_paths.begin(), n, paths_.begin());
    if (ctx.drive_sounds)
        sounds_ = DriveSounds::Loaded;
    switch (ctx.kind()) {
        case LadderContext::ArmKind::Mount: {
            const auto& mount = std::get<LadderContext::MountArm>(ctx.arm);

            if (mount.slot == MinimigCore::kKickstartSlot
                || mount.slot == MinimigCore::kExtRomSlot
                || hard_disk_on(mount.slot)
                || cd_drive_on(mount.slot)) {
                slot_ = mount.slot;
                picked_.assign(mount.image);
                rung_ = Rung::Bind;
            } else if (start_game_on(mount.slot)) {
                slot_ = mount.slot;
                picked_.assign(mount.image);
                rung_ = Rung::Start;
            } else if (mount.slot.below<MinimigCore::kFloppyDrives>()) {
                slot_ = mount.slot;
                picked_.assign(mount.image);
                rung_ = Rung::Floppy;
            }
            break;
        }
        case LadderContext::ArmKind::Reset:
            rung_ = Rung::Sample;
            starts_nic_ = true;
            break;
        case LadderContext::ArmKind::Restore:
            config_.assign(std::get<LadderContext::RestoreArm>(ctx.arm).config);

            boots_ = paths_[MinimigCore::kKickstartSlot].empty();
            starts_nic_ = boots_;
            reload_ = true;
            rung_ = Rung::Restore;
            break;
        case LadderContext::ArmKind::CoreStart:
            break;
        case LadderContext::ArmKind::kCount:
            break;
    }
}

Ex<bool> MinimigLadder::on_step(ILadderHost& host) {
    TASTY_SEAT_BODY(MinimigLadder);

    auto drained = drain_(host);
    if (!drained)
        return std::unexpected(drained.error());
    if (!*drained)
        return false;
    switch (rung_) {
        case Rung::Bind:
            return bind_pick_(host);
        case Rung::Floppy:
            return bind_floppy_(host);
        case Rung::Start:
            return start_game_(host);
        case Rung::Sample:
            return sample_live_(host);
        case Rung::Restore:
            restore_(host);
            rung_ = boots_ ? Rung::Prologue : Rung::Report;
            return false;
        case Rung::Prologue:
            prologue_(host);
            return false;
        case Rung::Draw:
            draw_();
            rung_ = Rung::Credits;
            return false;
        case Rung::Credits:
            credits_();
            rung_ = Rung::Report;
            return false;
        case Rung::Report:
            announce_(host);
            rung_ = Rung::Machine;
            return false;
        case Rung::Machine:
            machine_(host);
            rung_ = Rung::Hrtmon;
            return false;
        case Rung::Hrtmon:
            hrtmon_(host);
            rung_ = reload_ ? Rung::Kickstart : Rung::Release;
            return false;
        case Rung::Kickstart:
            kickstart_(host);
            return false;
        case Rung::Release:

            if (starts_nic_)
                host.reset_share();
            release_(host);
            rung_ = Rung::WriteBack;
            return false;
        case Rung::WriteBack:
            return write_back_(host);
        case Rung::Nic:
            return start_nic_(host);
        case Rung::Done:
            return true;
    }
    return true;
}

Ex<bool> MinimigLadder::drain_(ILadderHost& host) {
    while (run_ || staged_ || !frames_.empty()) {

        if (staged_ || (!run_ && frames_.next_is_staged())) {
            auto copied = stage_step_(host);
            if (!copied)
                return std::unexpected(copied.error());
            if (!*copied)
                return false;
            continue;
        }
        if (!run_) {
            FrameQueue::Run next = frames_.take();

            act_ = frames_.empty() || frames_.next_is_staged() ? host.next_act().narrow()
                                                               : proto::ActKey16{};
            auto run = PayloadPieces::of_bytes(
                std::move(next.bytes),
                {},
                PayloadPieces::Frame{.dest = kFrameDest, .chunk = next.frame, .act = act_}
            );
            if (!run)
                return std::unexpected(run.error());
            run_ = std::move(*run);
        }
        auto pass = run_->step(host);
        if (!pass)
            return std::unexpected(pass.error());
        if (*pass != PayloadPieces::Pass::Done)
            return false;
        report_.bytes_downloaded += run_->size();
        run_.reset();
        if (act_)
            answer_due_ = os::Deadline::at_point(now() + kAnswerBound);
    }
    auto answered = answer_(host);
    if (!answered)
        return std::unexpected(answered.error());
    if (!*answered)
        return false;

    if (hold_)
        held_until_ = os::Deadline::at_point(now() + *std::exchange(hold_, std::nullopt));
    if (held_until_) {
        if (!held_until_->expired_at(now()))
            return false;
        held_until_.reset();
    }
    return true;
}

Ex<bool> MinimigLadder::answer_(ILadderHost& host) {
    if (!act_)
        return true;
    switch (host.payload_answer(act_)) {
        case FileTxAnswer::Pending:
            if (answer_due_.expired_at(now()))
                return std::unexpected(Error{Errc::timeout, ERR_SITE(), 0});
            return false;
        case FileTxAnswer::Served:
            break;
        case FileTxAnswer::Dropped:
            return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
    }
    act_ = proto::ActKey16{};
    return true;
}

Ex<bool> MinimigLadder::stage_step_(ILadderHost& host) {
    auto answered = answer_(host);
    if (!answered)
        return std::unexpected(answered.error());
    if (!*answered)
        return false;
    IStagedCopy* const stager = host.stager();
    if (stager == nullptr)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    if (!staged_) {
        staged_ = frames_.take_staged();
        staged_posted_ = false;
    }
    if (!staged_posted_) {
        auto posted = stager->post(*staged_, now());
        if (!posted)
            return std::unexpected(posted.error());
        staged_posted_ = true;
        return false;
    }
    auto done = stager->poll(now());
    if (!done)
        return std::unexpected(done.error());
    if (!*done)
        return false;
    report_.bytes_downloaded += staged_->size();
    staged_.reset();
    return true;
}

void MinimigLadder::reset_(ILadderHost& host, hal::LinkWord lines) {
    frames_.reg(FrameOp::Reset, lines);
    frames_.stage_writes(host.stager() != nullptr && lines.intersects(kHaltCpu));
}

void MinimigLadder::rom_blocks_(ILadderHost& host, BusAddr at, std::span<const std::byte> bytes) {
    if (host.stager() != nullptr) {
        frames_.stage(at, bytes);
    } else {
        frames_.mem_blocks(at, bytes);
    }
}

Ex<bool> MinimigLadder::bind_pick_(ILadderHost& host) {
    auto ordered = order_bind_mount(host, slot_, picked_);
    if (!ordered)
        return std::unexpected(ordered.error());
    if (!*ordered)
        return false;
    rung_ = Rung::Done;
    return true;
}

Ex<bool> MinimigLadder::bind_floppy_(ILadderHost& host) {
    if (mount_slot_bounded(host, slot_.block_slot(), picked_) == MountState::Pending)
        return false;
    rung_ = Rung::Done;
    return true;
}

Ex<bool> MinimigLadder::start_game_(ILadderHost& host) {
    const std::optional<StartGame> game = start_game_on(slot_);
    if (!game) {
        rung_ = Rung::Done;
        return true;
    }
    if (!picked_.empty()) {
        const StartGame::Roms roms{
            .kickstart = file_size_(preset_home_(MinimigConfig::preset_kickstart(game->preset))),
            .ext = file_size_(preset_home_(MinimigConfig::preset_ext_rom(game->preset)))
        };

        if (!game->startable(roms) || host.option_greyed(tag_of(game->row))) {
            steps_refused_.add();
            rung_ = Rung::Done;
            return true;
        }
        start_kickstart_ = roms.kickstart;
    }
    auto ordered = order_bind_mount(host, game->disc.slot, picked_);
    if (!ordered)
        return std::unexpected(ordered.error());
    if (!*ordered)
        return false;
    if (picked_.empty()) {
        rung_ = Rung::Done;
        return true;
    }
    const std::array facts{fact_byte(game->fact_for(start_kickstart_))};
    if (!host.order_load_facts(facts))
        steps_refused_.add();
    start_ = game;
    starts_nic_ = true;
    rung_ = Rung::Sample;
    return false;
}

proto::FileSize MinimigLadder::file_size_(std::string_view path) const {
    if (path.empty())
        return {};
    auto file = vfs_.open(path, svc::OpenMode::Read);
    if (!file)
        return {};
    const auto size = (*file)->size();
    return size ? *size : proto::FileSize{};
}

Ex<bool> MinimigLadder::sample_live_(ILadderHost& host) {
    const std::span<const std::byte> live = host.config_value(cfg_.image);
    if (live.size() != cfg_.image.size()) {
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    }
    port_set_ = cfg_.user_port() != MinimigConfig::UserPort::Mt32Pi;

    if (start_) {
        cfg_.apply(start_->preset, start_kickstart_);
        cfg_.set_drive_image(start_->disc.drive, picked_);
    }
    held_kickstart_.assign(cfg_.kickstart());

    reload_ = cfg_.kickstart() != paths_[MinimigCore::kKickstartSlot]
        || cfg_.ext_rom() != paths_[MinimigCore::kExtRomSlot];
    rung_ = Rung::Machine;
    return false;
}

void MinimigLadder::restore_(ILadderHost& host) {
    MinimigConfig live{};
    port_set_ = host.config_value(live.image).size() == live.image.size()
        && live.user_port() != MinimigConfig::UserPort::Mt32Pi;
    const std::vector<std::byte> file = read_(config_, kConfigReadCap);
    const std::optional<MinimigConfig::Refusal> refused = MinimigConfig::refusal(file);
    defaulted_ = refused.has_value();
    if (refused && vfs_.probe().file_exists(config_))
        log_refused_config_(*refused);
    cfg_ = MinimigConfig::from_file(file);
    held_kickstart_.assign(cfg_.kickstart());
    if (defaulted_)
        cfg_.set_kickstart(home_kickstart_());
}

void MinimigLadder::log_refused_config_(MinimigConfig::Refusal why) const {
    const std::string reason{MinimigConfig::refusal_text(why)};
    std::fprintf(
        stderr,
        "mister: Minimig: configuration %s refused, %" PRIu64 " bytes: %s; the defaults are used\n",
        config_.c_str(),
        file_size_(config_).file_word<std::uint64_t>(),
        reason.c_str()
    );
}

void MinimigLadder::load_drive_sounds_(ILadderHost& host) {
    const auto found = vfs_.find_in(
        {.dir = svc::find_games_dir(folders_.home.view(), vfs_), .name = kDriveSoundFile}
    );
    if (!found)
        return;
    const std::vector<DriveSoundPiece> sounds = drive_sound_pieces(
        read_(*found, kDriveSoundReadCap)
    );
    if (sounds.empty())
        return;
    std::vector<WindowPiece> writes;
    writes.reserve(sounds.size());
    for (const DriveSoundPiece& p : sounds)
        writes.push_back({.at = p.at, .bytes = p.bytes});
    if (!host.fill_window(kDriveSoundsRegion, writes))
        return;
    sounds_ = DriveSounds::Loaded;
    constexpr std::array kFacts{fact_byte(MinimigFact::DriveSoundsLoaded)};
    if (!host.order_load_facts(kFacts))
        steps_refused_.add();
}

void MinimigLadder::prologue_(ILadderHost& host) {
    reset_(host, kHeldInReset);
    reset_(host, kHeld);
    load_drive_sounds_(host);
    if (!host.boot_screen()) {
        rung_ = Rung::Report;
        return;
    }
    frames_.reg(FrameOp::Video, kBootVideo);
    frames_.reg(FrameOp::Audio, kBootAudio);
    hold_after_drain_(kVideoSettle);
    rung_ = Rung::Draw;
}

void MinimigLadder::draw_() {
    frames_.reg(FrameOp::Memory, kBootMemory);
    const std::vector<std::byte> logo = read_home_(kLogoFile, BootScreen::kLogoBytes);
    const std::vector<std::byte> ball = read_home_(kBallFile, BootScreen::kBallBytes);
    const std::vector<std::byte> copper = read_home_(kCopperFile, BootScreen::kCopperBytes);
    BootScreen::draw(frames_, BootScreen::Assets{.logo = logo, .ball = ball, .copper = copper});
    hold_after_drain_(kScreenHold);
}

void MinimigLadder::credits_() {
    screen_.print(frames_, "Minimig-AGA by Rok Krajnc. MiSTer port by Alexey Melnikov.");
    screen_.print(frames_, " ");
    screen_.print(frames_, "Original Minimig by Dennis van Weeren");
    screen_.print(
        frames_,
        "Updates by Jakub Bednarski, Tobias Gubener, Sascha Boing, "
        "A.M. Robinson & others"
    );
    screen_.print(frames_, " ");
}

void MinimigLadder::announce_(ILadderHost& host) {
    if (defaulted_)
        screen_.print(frames_, ">>> No config found. Using defaults. <<<");
    count_refusal_(detach_floppies_(host));
    screen_.print(frames_, cfg_.summary_line().view());

    if (host.key_held(kKeyForcesNtsc)) {
        screen_.print(frames_, "Forcing NTSC video ...");
        count_refusal_(force_video_(host, MinimigFact::ForceNtsc));
    } else if (host.key_held(kKeyForcesPal)) {
        screen_.print(frames_, "Forcing PAL video ...");
        count_refusal_(force_video_(host, MinimigFact::ForcePal));
    }
}

void MinimigLadder::machine_(ILadderHost& host) {
    frames_.reg(FrameOp::Cpu, cfg_.cpu_word());
    if (!reload_) {
        frames_.reg(FrameOp::Chipset, cfg_.chipset_word());
        frames_.reg(FrameOp::Floppy, cfg_.floppy_word());
    }
    count_refusal_(reset_hard_disks_(host));
    reset_(host, kHaltCpu);
    frames_.reg(FrameOp::Hdd, cfg_.hdd_word(open_hard_disks_()));
    count_refusal_(open_cd_drives_(host));
    frames_.reg(FrameOp::Memory, cfg_.memory_word());
    frames_.reg(FrameOp::Cpu, cfg_.cpu_word());
    frames_.reg(FrameOp::Chipset, cfg_.chipset_word());
    frames_.reg(FrameOp::Floppy, cfg_.floppy_word());
}

void MinimigLadder::action_replay_(ILadderHost& host) {
    frames_.ext_cfg(cfg_.ext_cfg_halves(sounds_));
    const std::vector<std::byte> rom = read_home_(kActionReplayFile, kActionReplayReadCap);
    const proto::FileSize size = proto::FileSize::of(std::span<const std::byte>(rom));
    if (size.empty() || size > kLargestActionReplay)
        return;
    rom_blocks_(host, kActionReplayRom, rom);
}

void MinimigLadder::hrtmon_(ILadderHost& host) {
    if (!cfg_.hrtmon())
        return;
    if (cfg_.ext_cfg().action_replay()) {
        action_replay_(host);
        return;
    }
    const std::vector<std::byte> rom = read_home_(kHrtmonFile, kHrtmonReadCap);
    const proto::FileSize size = proto::FileSize::of(std::span<const std::byte>(rom));
    if (size.empty() || size > hrtmon::kLargestRom)
        return;
    rom_blocks_(host, kHrtmonRom, rom);
    frames_.mem(kHrtmonRom + hrtmon::kConfigAt, hrtmon::config_block(cfg_));
    frames_.mem(kHrtmonRom + hrtmon::kMaxChipAt, hrtmon::max_chip(cfg_));
}

void MinimigLadder::kickstart_(ILadderHost& host) {
    reset_(host, kHeld);
    const std::string kick = preset_home_(cfg_.kickstart());
    const std::string ext = preset_home_(cfg_.ext_rom());
    if (kick != cfg_.kickstart() || ext != cfg_.ext_rom()) {
        cfg_.set_kickstart(kick);
        cfg_.set_ext_rom(ext);
    }
    bool uploaded = !cfg_.ext_rom().empty() && upload_with_ext_rom_(host);

    if (!uploaded)
        uploaded = upload_kickstart_(host, cfg_.kickstart());
    if (!uploaded) {
        cfg_.set_kickstart(home_kickstart_());
        uploaded = upload_kickstart_(host, cfg_.kickstart());
    }
    if (!uploaded) {
        cfg_.set_kickstart(mm_cfg::kKickstartName);
        uploaded = upload_kickstart_(host, cfg_.kickstart());
    }
    renamed_ = cfg_.kickstart() != held_kickstart_;
    ext_owed_ = false;
    paths_[MinimigCore::kKickstartSlot].assign(cfg_.kickstart());
    paths_[MinimigCore::kExtRomSlot].assign(cfg_.ext_rom());
    if (!uploaded) {

        screen_.print(frames_, "No Kickstart loaded. Press F12 for settings.");
        screen_.print(frames_, "** Halted! **");
        halted_ = true;
        rung_ = Rung::WriteBack;
        return;
    }
    report_.bios_found = true;
    rung_ = Rung::Release;
}

void MinimigLadder::release_(ILadderHost& host) {
    if (!reload_) {
        paths_[MinimigCore::kKickstartSlot].assign(cfg_.kickstart());
        paths_[MinimigCore::kExtRomSlot].assign(cfg_.ext_rom());
    }
    reset_(host, kHeldInReset);
    reset_(host, kRunning);
    frames_.reg(FrameOp::Video, cfg_.video_word());
    frames_.reg(FrameOp::Audio, cfg_.audio_word());
    frames_.reg(FrameOp::Joy, cfg_.joy_word());

    if (port_set_ || cfg_.user_port() != MinimigConfig::UserPort::Mt32Pi)
        frames_.reg(FrameOp::UserPort, cfg_.user_port_word());
    frames_.ext_cfg(cfg_.ext_cfg_halves(sounds_));
}

Ex<bool> MinimigLadder::write_back_(ILadderHost& host) {
    if (renamed_) {
        auto ordered = order_bind_mount(host, MinimigCore::kKickstartSlot, cfg_.kickstart());
        if (!ordered)
            return std::unexpected(ordered.error());
        if (!*ordered)
            return false;
        renamed_ = false;
        ext_owed_ = !cfg_.ext_rom().empty();
    }
    if (ext_owed_) {
        auto ordered = order_bind_mount(host, MinimigCore::kExtRomSlot, cfg_.ext_rom());
        if (!ordered)
            return std::unexpected(ordered.error());
        if (!*ordered)
            return false;
        ext_owed_ = false;
    }
    if (starts_nic_) {
        count_refusal_(reset_cd_drives_(host));
        rung_ = Rung::Nic;
        return false;
    }
    rung_ = Rung::Done;
    return true;
}

bool MinimigLadder::start_nic_(ILadderHost& host) {
    if (!host.start_nic(cfg_.nic_link()))
        return false;
    rung_ = Rung::Done;
    return true;
}

std::string MinimigLadder::preset_home_(std::string_view path) const {
    constexpr std::string_view kPresetDir = "Games/Amiga/";
    if (!path.starts_with(kPresetDir))
        return std::string{path};
    std::string home = svc::games_dir(folders_.home.view(), vfs_)
        + '/'
        + std::string{path.substr(kPresetDir.size())};
    return vfs_.probe().file_exists(home) ? home : std::string{path};
}

std::string MinimigLadder::home_kickstart_() const {
    return svc::games_dir(folders_.home.view(), vfs_) + '/' + std::string(mm_cfg::kKickstartName);
}

bool MinimigLadder::upload_kickstart_(ILadderHost& host, std::string_view path) {
    const std::vector<std::byte> file = read_(path, Kickstart::kReadCap);
    if (file.empty())
        return false;
    const std::vector<std::byte> key = read_home_(kKeyFile, Kickstart::kKeyBuffer);

    frames_.discard_residents();
    const std::optional<Kickstart> rom = Kickstart::route(file, Kickstart::Key::usable(key));
    if (!rom)
        return false;
    queue_(host, *rom);
    return true;
}

bool MinimigLadder::upload_with_ext_rom_(ILadderHost& host) {
    const std::vector<std::byte> ext = read_(cfg_.ext_rom(), Kickstart::kReadCap);
    const std::vector<std::byte> kick = read_(cfg_.kickstart(), Kickstart::kReadCap);
    const std::optional<Kickstart> rom = Kickstart::with_ext_rom({.kick = kick, .ext = ext});
    if (!rom)
        return false;
    frames_.discard_residents();
    queue_(host, *rom);
    return true;
}

void MinimigLadder::queue_(ILadderHost& host, const Kickstart& rom) {
    for (const Kickstart::Region& region : rom.regions)
        rom_blocks_(host, region.at, region.bytes);

    constexpr std::array<std::byte, 2> kNoTag{};
    if (rom.clears_tag)
        frames_.mem(kKickstartMirror, kNoTag);
    report_.assets_loaded.add();
}

Ex<void> MinimigLadder::detach_floppies_(ILadderHost& host) {
    constexpr std::array kFacts{fact_byte(MinimigFact::DetachFloppies)};
    if (!host.order_load_facts(kFacts))
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    return {};
}

Ex<void> MinimigLadder::force_video_(ILadderHost& host, MinimigFact forced) {
    cfg_.set_ntsc(forced == MinimigFact::ForceNtsc);
    const std::array facts{fact_byte(forced)};
    if (!host.order_load_facts(facts))
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    return {};
}

Ex<void> MinimigLadder::reset_hard_disks_(ILadderHost& host) {
    constexpr std::array kFacts{fact_byte(MinimigFact::BindHardDisks)};
    if (!host.order_load_facts(kFacts))
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    return {};
}

MinimigConfig::IdeUnits MinimigLadder::open_hard_disks_() const {
    MinimigConfig::IdeUnits opened{};
    for (const HardDisk& disk : kHardDisks) {
        const std::string_view path = cfg_.drive_image(disk.drive);
        if (!cfg_.unit_enabled(disk.drive) || path.empty())
            continue;
        if (vfs_.open(path, svc::OpenMode::Read))
            opened = opened.with(disk.drive);
    }
    return opened;
}

Ex<void> MinimigLadder::open_cd_drives_(ILadderHost& host) {
    constexpr std::array kFacts{fact_byte(MinimigFact::BindCdDrives)};
    if (!host.order_load_facts(kFacts))
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    return {};
}

Ex<void> MinimigLadder::reset_cd_drives_(ILadderHost& host) {
    constexpr std::array kFacts{fact_byte(MinimigFact::CdReset)};
    if (!host.order_load_facts(kFacts))
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    return {};
}

std::vector<std::byte> MinimigLadder::read_(std::string_view path, proto::FileSize cap) const {
    if (path.empty())
        return {};
    auto bytes = svc::read_bounded(vfs_, path, cap.file_word<std::uint64_t>());
    if (!bytes)
        return {};
    return std::move(*bytes);
}

std::vector<std::byte> MinimigLadder::read_home_(std::string_view name, proto::FileSize cap) const {
    std::vector<std::byte> bytes;
    if (auto found = vfs_.find_in(
            {.dir = svc::find_games_dir(folders_.home.view(), vfs_), .name = name}
        )) {
        bytes = read_(*found, cap);
    }
    if (bytes.empty())
        bytes = read_(name, cap);
    return bytes;
}

}
