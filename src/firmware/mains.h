// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/api/api_main.h"
#include "app/capture/capture_main.h"
#include "app/capture/encode_main.h"
#include "app/capture/rec_write_main.h"
#include "app/connect/connect_main.h"
#include "app/hd/hd_osd_main.h"
#include "app/input/input_main.h"
#include "app/launcher/launcher_main.h"
#include "app/pcm/pcm_main.h"
#include "app/rt_main.h"
#include "boot_parts.h"
#include "diag_main.h"
#include "infra/prelude.h"
#include "io_riders.h"
#include "infra/seat.h"
#include "infra/seat_set.h"
#include "main_cx.h"
#include "process_main.h"
#include "reactor/frame_main.h"
#include "residents.h"
#include "seat_set.h"
#include "spine_park.h"
#include "svc/disc/prefetch_main.h"
#include "svc/io_main.h"
#include "svc/nic_main.h"
#include "ui_main.h"

namespace mister::fw {

struct Mains {
    TASTY_SEAT_EXEMPT(boot);

    struct Latched {
        TASTY_SEAT_EXEMPT(boot);

        Latched(const MainCx& cx, Residents& r) noexcept;
        std::optional<app::launcher::LauncherMain> launcher;
        std::optional<app::hd::HdOsdMain> hd;
        std::optional<app::connect::ConnectMain> connect;
        std::optional<app::api::ApiMain> api;
    };

    Mains(const BootParts& plat, const MainCx& cx, Residents& r, SpinePark park) noexcept;

    void latch(const MainCx& cx, Residents& r) noexcept;
    [[nodiscard]] MainSlots slots() noexcept;
    [[nodiscard]] infra::SeatSet pause_seats() noexcept;

    app::RtMain rt;
    std::optional<ProcessMain> main;
    std::optional<DiagMain> diag;
    std::optional<UiMain> ui;
    std::optional<reactor::FrameMain> frame;
    std::optional<app::input::InputMain> input;
    std::optional<app::pcm::PcmMain> pcm;
    std::optional<svc::disc::PrefetchMain> prefetch;
    std::optional<svc::IoMain> io;
    std::optional<svc::NicMain> nic;
    std::optional<app::capture::CaptureMain> capture;
    std::optional<app::capture::EncodeMain> encode;
    std::optional<app::capture::RecWriteMain> rec_write;
    std::optional<Latched> latched;

private:
    [[nodiscard]] static IoRiders riders_(Residents& r, const MainCx& cx) noexcept;
};

}
