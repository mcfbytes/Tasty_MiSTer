// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/link_condition.h"
#include "cores/cd_drive_state.h"
#include "cores/ladder_pc.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::app {

struct DiagCounters {
    LinkCondition link{};
    infra::Tally core_shutdowns{};
    std::uint8_t stage_status_change = 0;

    infra::Tally prefetch_park_timeouts{};

    infra::Tally disc_sync_decompress{};
    infra::Tally disc_park_timeouts{};
    infra::Tally disc_prefetch_refusals{};

    std::uint16_t last_error_code = 0;
    infra::ErrorSite last_error_site{};

    std::uint32_t last_error_detail = 0;

    bool ladder_live = false;

    cores::LadderPc ladder_pc{};
    infra::Tally ladder_rungs{};
    proto::FileSize ladder_bytes{};
    infra::Tally ladder_assets{};
    bool ladder_bios_found = false;
    bool ladder_disc_mounted = false;
    bool ladder_save_mounted = false;

    infra::Tally file_tx_count{};
    proto::FileSize file_tx_bytes{};
    proto::WideIoIndex file_tx_index{};

    infra::Tally file_tx_window{};
    infra::Tally file_tx_window_refusals{};
    std::uint16_t file_tx_window_refusal_code = 0;

    infra::Tally blk_rounds{};
    infra::Tally blk_served{};
    infra::Tally blk_blocks{};
    infra::Tally blk_errors{};
    std::uint16_t blk_err_code = 0;
    infra::Tally blk_oversize{};
    infra::Tally blk_unencodable{};
    infra::Tally blk_blank_filled{};
    infra::Tally blk_write_failures{};
    infra::Tally blk_stock{};
    infra::Tally blk_config{};
    infra::Tally blk_discarded{};

    infra::Tally blk_deferred{};
    infra::Tally blk_expired{};
    infra::Tally blk_pf_expired{};
    infra::Tally blk_staging_expired{};
    infra::Tally blk_stale{};

    infra::Tally cd_flow_waits{};
    infra::Tally cd_cdda_sectors{};

    infra::Tally cd_data_sectors{};
    infra::Tally cd_idle_ticks{};

    infra::Tally cd_gated_ticks{};
    std::uint32_t cd_drive_track = 0;
    std::int32_t cd_drive_lba = 0;
    std::int32_t cd_drive_audio_lba = 0;

    infra::Tally cd_substitutes{};
    infra::Tally cd_subcode_substitutes{};
    infra::Tally cd_not_resident{};

    infra::Tally cd_busy_ticks{};
    infra::Tally cd_egress_abandons{};

    cores::CdDriveState cd_drive_state = cores::CdDriveState::NoDisc;
    bool cd_drive_is_data = true;
    infra::Tally status_reply_refusals{};

    bool status_off_link = false;
    infra::Tally status_snapshot_adopts{};
    infra::Tally status_snapshot_stale{};

    infra::Tally stale_owner_steps{};
    infra::Tally start_answer_drops{};

    infra::Tally core_abandons{};

    infra::Tally info_poll_pushes{};

    infra::Tally fed_refusals{};

    infra::Tally osd_page_rows_link{};
    infra::Tally osd_status_rows_link{};

    infra::Tally open_saves_mounted{};
    infra::Tally open_save_refusals{};

    infra::Tally off_link_op_refusals{};
    infra::Tally off_link_op_overflows{};

    infra::Tally off_link_windows{};
    infra::Tally off_link_cuts{};
    infra::Tally off_link_refusals{};

    infra::Tally ladder_asset_refusals{};

    infra::Tally session_refused_edges{};
    infra::Tally core_refused_steps{};

    infra::Tally whole_refusals{};
    infra::Tally whole_load_rounds{};
    infra::Tally whole_load_contended{};

    infra::Tally late_closes{};
};

using DiagCountersCell = xthread::Telemetry<DiagCounters, SeatTag::RT>;

}
