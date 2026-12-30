// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/capture/capture_main.h"
#include "app/capture/encode_main.h"
#include "app/capture/rec_write_main.h"
#include "app/input/input_main.h"
#include "app/pcm/pcm_main.h"
#include "app/rt_main.h"
#include "app/ui_page_record.h"
#include "boot_parts.h"
#include "diag_main.h"
#include "infra/prelude.h"
#include "infra/opt_ref.h"
#include "io_riders.h"
#include "infra/seat.h"
#include "infra/seat_set.h"
#include "latched_mains.h"
#include "latched_seats.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "process_main.h"
#include "reactor/frame_main.h"
#include "residents.h"
#include "seat_set.h"
#include "spine_park.h"
#include "svc/config_snapshot.h"
#include "svc/disc/prefetch_main.h"
#include "svc/io_main.h"
#include "svc/nic_main.h"
#include "ui_main.h"

namespace mister::fw {

struct Mains {
    TASTY_SEAT_EXEMPT(boot);

    struct Latched {
        TASTY_SEAT_EXEMPT(boot);

        Latched(const MainCx& cx, LatchedSeats& seats) noexcept : mains(seats.mains(cx)) {}

        LatchedMains mains;
    };

    struct LatchTerms {
        infra::OptRef<LatchedSeats> seats;
        UiMain::BootLends ui;
        OpenVerdict& verdict;
    };

    Mains(const BootParts& plat, const MainCx& cx, Residents& r, SpinePark park) noexcept;

    void latch(const svc::ConfigSnapshot& boot, const LatchTerms& t) noexcept;

    void seat_latched(const MainCx& cx, infra::OptRef<LatchedSeats> seats) noexcept;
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
