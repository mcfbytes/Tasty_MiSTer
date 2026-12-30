// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "cores/boot_asset.h"
#include "cores/core_profile.h"
#include "cores/disc_restart.h"
#include "cores/ladder_carry.h"
#include "cores/ladder_context.h"
#include "cores/ladder_host.h"
#include "cores/ladder_pc.h"
#include "cores/payload_pieces.h"
#include "infra/tally.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/mailbox_words.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"
#include "svc/card_writer.h"
#include "svc/vfs.h"

namespace mister::cores {

class BootLadder {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Report {
        bool same_game = false;
        bool bios_found = false;
        bool disc_mounted = false;
        bool restart_withheld = false;
        bool save_mounted = false;
        bool save_detached = false;
        bool region_written = false;
        bool save_load_expired = false;
        bool savestate_hold_expired = false;
        proto::RegionCode region{};
        infra::Tally assets_loaded{};
        infra::Tally rungs{};
        infra::Tally bios_missing{};

        infra::Tally asset_refusals{};

        proto::FileSize bytes_downloaded{};
    };

    virtual ~BootLadder() = default;
    BootLadder(const BootLadder&) = delete;
    BootLadder& operator=(const BootLadder&) = delete;

    [[nodiscard]] Ex<bool> step(ILadderHost& host);

    [[nodiscard]] LadderPc pc() const noexcept { return do_pc(); }

    [[nodiscard]] bool done() const noexcept { return pc().is_done(); }

    [[nodiscard]] const Report& report() const noexcept { return report_; }

    [[nodiscard]] std::string_view refused_path() const noexcept { return refused_path_.view(); }

    [[nodiscard]] Error last_refusal() const noexcept { return refusal_; }

    [[nodiscard]] LadderCarry carry() const noexcept { return do_carry(); }

private:
    [[nodiscard]] virtual LadderPc do_pc() const noexcept = 0;

    [[nodiscard]] virtual LadderCarry do_carry() const noexcept {
        return LadderCarry{.last_dir = image_dir_};
    }

    [[nodiscard]] virtual Ex<bool> on_step(ILadderHost& host) = 0;

    [[nodiscard]] virtual bool steps_at_core_start() const noexcept { return false; }

protected:
    BootLadder(const CoreProfile& profile, const LadderContext& ctx);

    [[nodiscard]] bool core_start_armed() const noexcept { return core_start_; }

    [[nodiscard]] std::optional<std::string> resolve_row(const BootAsset& row) const;

    [[nodiscard]] Ex<AssetWait> load_row(ILadderHost& host, const BootAsset& row);

    [[nodiscard]] Ex<AssetWait> step_pieces_(ILadderHost& host);

    [[nodiscard]] bool group_gates(BootGroup group) const;

    [[nodiscard]] Ex<std::string> save_path_for(std::string_view image);

    [[nodiscard]] Ex<std::string> dir_save_path_for(std::string_view dir);

    [[nodiscard]] MountState mount_bounded(ILadderHost& host, std::string_view path);

    [[nodiscard]] MountState mount_slot_bounded(
        ILadderHost& host,
        proto::SlotIndex slot,
        std::string_view path
    );

    [[nodiscard]] bool mount_outstanding() const noexcept { return static_cast<bool>(mount_gen_); }

    [[nodiscard]] const MountStatus& mount_answer() const noexcept { return mount_answer_; }

    [[nodiscard]] bool prepare_save(ILadderHost& host, std::string_view path);

    [[nodiscard]] proto::FileSize save_size() const noexcept { return save_size_; }

    [[nodiscard]] std::string_view save_name() const noexcept { return save_path_; }

    [[nodiscard]] Ex<void> resolve_save_();

    [[nodiscard]] Ex<void> resolve_dir_save_(std::string_view dir);

    [[nodiscard]] Ex<bool> prepare_save_once_(ILadderHost& host);

    [[nodiscard]] Ex<bool> mount_save_rung_(ILadderHost& host);

    [[nodiscard]] bool save_loaded_(ILadderHost& host);

    [[nodiscard]] bool hold_reset_(ILadderHost& host);

    [[nodiscard]] bool release_reset_(ILadderHost& host);

    [[nodiscard]] bool pulse_reset_(ILadderHost& host, std::chrono::microseconds pulse);

    [[nodiscard]] bool reset_held_() const noexcept { return bit0_asserted_; }

    [[nodiscard]] bool order_mount_save(ILadderHost& host, std::string_view path, bool bracketed);
    [[nodiscard]] bool order_announce_disc(ILadderHost& host, proto::FileSize size_bytes);
    [[nodiscard]] bool order_notify_mount(ILadderHost& host, bool loaded);
    [[nodiscard]] bool order_status_bit0(ILadderHost& host, bool asserted);
    [[nodiscard]] bool order_reset(ILadderHost& host);
    [[nodiscard]] bool order_disc_payload(
        ILadderHost& host,
        const proto::LinkOp::StageDiscPayload& facts = {}
    );

    [[nodiscard]] bool order_set_index(ILadderHost& host, WideIoIndex dest);

    [[nodiscard]] bool order_register_write(
        ILadderHost& host,
        proto::UioOp opcode,
        const proto::MailboxWords& words
    );

    [[nodiscard]] Ex<bool> order_bind_mount(
        ILadderHost& host,
        proto::IoIndex slot,
        std::string_view image
    );
    [[nodiscard]] os::RawMonotonicClock::time_point now() const;

    const CoreProfile& profile_;
    const CoreFolders folders_;
    const svc::Vfs& vfs_;
    svc::CardWriter card_;
    const os::IClock& clock_;

    [[nodiscard]] std::string_view image_path() const noexcept { return image_; }

    [[nodiscard]] std::string_view image_dir() const noexcept { return image_dir_; }

    [[nodiscard]] DiscRestart disc_restart() const noexcept { return restart_; }

    [[nodiscard]] bool withheld_by_folder_() const;

    FixedStr<1024, StrFit::Clip> load_path_{};
    FixedStr<1024, StrFit::Clip> refused_path_{};
    Error refusal_{};
    std::optional<PayloadPieces> pieces_{};

    enum class Half : std::uint8_t {
        Fresh,
        FirstOrdered,
        Settled,
    };

    Report report_{};

private:
    std::string image_;
    std::string image_dir_;
    DiscRestart restart_ = DiscRestart::ByFolder;
    std::string save_path_;
    bool save_ready_ = false;
    os::RawMonotonicClock::time_point reset_hold_{};
    os::Deadline mount_due_{os::Deadline::immediate()};
    bool bit0_asserted_ = false;

    [[nodiscard]] Ex<std::string> save_in_folder_(
        std::string_view leaf,
        std::span<const std::string_view> disc_words
    );

    [[nodiscard]] bool finish_acts_(ILadderHost& host);

    [[nodiscard]] Ex<bool> step_start_row_(ILadderHost& host);

    std::span<const BootAsset> start_rows_{};
    std::size_t start_row_ = 0;
    bool core_start_ = false;
    bool index0_taken_ = false;
    bool cheats_ordered_ = false;
    proto::ActKey mount_gen_{};
    proto::ActKey save_gen_{};
    proto::ActKey save_load_gen_{};
    os::Deadline save_load_due_{os::Deadline::immediate()};
    proto::FileSize save_size_{};
    bool save_exists_ = false;
    MountStatus mount_answer_{};
};

}
