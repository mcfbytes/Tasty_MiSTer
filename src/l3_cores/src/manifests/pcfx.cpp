// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/manifests/pcfx.h"

#include <cstddef>
#include <string_view>

#include "cores/pcfx/pcfx_core.h"
#include "cores/pcfx/pcfx_ladder.h"

namespace mister::cores::manifests {

std::unique_ptr<Core> make_pcfx(const CoreProfile& p, const CoreGrant& g) {
    return std::make_unique<pcfx::PcfxCore>(p, kPcfxCuePolicy, g.services);
}

std::unique_ptr<BootLadder> make_pcfx_ladder(const CoreProfile& p, const LadderContext& ctx) {
    return std::make_unique<pcfx::PcfxLadder>(p, ctx);
}

static_assert(kPcfx.kind == CoreKind::Pcfx);
static_assert(
    kPcfx.name == std::string_view{"PCFX"},
    "pcfx.cpp is_pcfx: strcasecmp(user_io_get_core_name(1), \"PCFX\")"
);
static_assert(kPcfx.services.empty(), "pcfx.cpp pcfx_poll sends no private opcode");
static_assert(
    kPcfx.slots.size() == 3
        && kPcfx.slots[0].index == IoIndex{0}
        && kPcfx.slots[0].extensions == std::string_view{"CUECHDISO"}
        && kPcfx.slots[0].role == SlotRole::Disc
        && !kPcfx.slots[0].writable,
    "PCFX.sv CONF_STR: S0,CUECHDISO,CD-ROM"
);
static_assert(
    kPcfx.slots[1].index == IoIndex{1}
        && kPcfx.slots[1].role == SlotRole::Save
        && kPcfx.slots[1].writable,
    "pcfx.h PCFX_SLOT_BACKUP 1: the host mounts it, no CONF_STR row does"
);
static_assert(
    kPcfx.slots[2].index == IoIndex{2}
        && kPcfx.slots[2].extensions == std::string_view{"BMPFXB"}
        && kPcfx.slots[2].role == SlotRole::Save
        && kPcfx.slots[2].writable
        && kPcfx.slots[2].swap_quiet == pcfx::kSaveQuiet,
    "PCFX.sv CONF_STR: SC2,BMPFXB,FX-BMP card; pcfx.cpp quiet_at holds its change"
);
static_assert(
    role_of(kPcfx, IoIndex{3}) == SlotRole::Save,
    "pcfx.cpp pcfx_set_image: any index but the disc's is a plain file mount"
);
static_assert(
    kPcfx.staging.disc_slot == IoIndex{0}
        && kPcfx.staging.save
        && kPcfx.staging.save->slot == IoIndex{1}
        && kPcfx.staging.save->pre_bytes == proto::FileSize{32 * 1024}
        && !kPcfx.staging.save->pre_on_empty,
    "pcfx.cpp mount_backup: user_io_file_mount(path, 1, 1, BACKUP_SIZE)"
);
static_assert(
    kPcfx.staging.save && !kPcfx.staging.save->bracket && kPcfx.staging.save->load_bytes.empty(),
    "pcfx.cpp mount_backup: no bracket; PCFX.sv holds itself while bk_loading"
);
static_assert(
    kPcfx.staging.save && kPcfx.staging.save->start_dir == std::string_view{"backup"},
    "pcfx.cpp mount_backup: with no game the file is backup.sav"
);
static_assert(
    kPcfxBootRecord.size() == 28
        && kPcfx.blank_save.declared()
        && kPcfx.blank_save.label.empty()
        && kPcfx.blank_save.volume.empty(),
    "pcfx.cpp make_empty_backup: 28 bytes at 0, three at 0x80; no stored file is judged"
);
static_assert(
    kPcfx.card_rows.size() == 2
        && kPcfx.card_rows[0].bit == proto::StatusBit{30}
        && kPcfx.card_rows[0].act == CardRow::Act::New
        && kPcfx.card_rows[0].bytes == proto::FileSize{128 * 1024}
        && kPcfx.card_rows[1].bit == proto::StatusBit{2}
        && kPcfx.card_rows[1].act == CardRow::Act::Eject,
    "PCFX.sv CONF_STR: R[30],Create new FX-BMP card; R[2],Eject FX-BMP card"
);
static_assert(
    !kPcfx.reset.toggle_reacts && !kPcfx.reset.button_reacts && !kPcfx.reset.toggle_ejects,
    "upstream has no PC-FX arm in either reset path"
);
static_assert(!kPcfx.host.cheats.reset_on_mount, "upstream loads no cheats for this core");
static_assert(
    !kPcfx.host.image_rows_no_zip,
    "menu.cpp: the disc row alone loses zip; the card row browses as any S row"
);
static_assert(!kPcfx.sector_program, "the disc slot is served six blocks an ask, over SPI only");
static_assert(
    kPcfxCuePolicy.chain_audio_files,
    "the CUE chains its audio files too, whatever their byte order"
);
static_assert(pcfx::kBlockBytes * 6 == 14'688, "pcfx_cd_host.sv: six blocks under one sd_ack");

}
