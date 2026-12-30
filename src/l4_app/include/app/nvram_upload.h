// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/event.h"
#include "cores/core_folders.h"
#include "cores/save_home.h"
#include "hal/spi_transport.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "app/log_lane.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/link/wire.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores {
class Core;
class ISaveUpload;
}

namespace mister::app {

class SaveUploadRelay;

class NvramUpload {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Tally {
        TASTY_SEAT_EXEMPT(component);
        infra::Tally save_uploads{};
        infra::Tally save_upload_errors{};
    };

    struct SaveCtx {
        infra::OptRef<cores::Core> core{};
        bool fenced = false;
        cores::FolderName folder{};
    };

    NvramUpload(
        infra::OptRef<const svc::Vfs> vfs,
        SaveUploadRelay& saves,
        LogLane& log_lane
    ) noexcept
        : vfs_(vfs),
          saves_(saves),
          log_lane_(log_lane.producer()) {}

    [[nodiscard]] Ex<std::size_t> flush_save_upload(hal::ISpiTransport& link, const SaveCtx& ctx);

    [[nodiscard]] Ex<std::size_t> save_upload_now(const SaveCtx& ctx);

    [[nodiscard]] bool save_upload_counted(const SaveCtx& ctx) noexcept;

    [[nodiscard]] bool settle_step(proto::link::Wire& wire, bool fio_free);

    [[nodiscard]] bool saves_drained() const noexcept;

    [[nodiscard]] std::optional<InfoId> take_lost_notice() noexcept;

    void count_error() noexcept { tally_.save_upload_errors.add(); }

private:
    friend struct NvramUploadTestAccess;

    [[nodiscard]] Ex<std::size_t> write_save_upload_(cores::ISaveUpload& up, const SaveCtx& ctx);

    infra::OptRef<const svc::Vfs> vfs_{};
    SaveUploadRelay& saves_;
    LogLane::Producer log_lane_;
    Tally tally_{};
    cores::SaveHome home_ = cores::SaveHome::ConfigNvram;
    infra::Tally lost_told_{};
    bool ask_refused_ = false;
};

}
