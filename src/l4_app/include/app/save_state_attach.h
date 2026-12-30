// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "app/event_sink.h"
#include "app/load_window_map.h"
#include "app/path_text.h"
#include "app/save_state_facts.h"
#include "cores/core_folders.h"
#include "cores/registry.h"
#include "cores/save_copy_level.h"
#include "hal/fpga_aperture.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/wrapping.h"
#include "infra/xthread/inbox.h"
#include "infra/xthread/loan_channel.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "infra/seat_owner_ui.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/park_wake.h"
#include "os/clock.h"
#include "proto/save_state_decl.h"
#include "proto/link/savestate_engine.h"
#include "proto/link/save_primer.h"
#include "svc/card_writer.h"
#include "svc/io_coworker.h"
#include "svc/vfs.h"

namespace mister::app {

struct PrimeAbortLevel {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr PrimeAbortLevel next() const noexcept {
        const std::uint32_t after = infra::wrapping_add(v, 1u);
        return PrimeAbortLevel{after == 0u ? 1u : after};
    }

    friend constexpr bool operator==(PrimeAbortLevel, PrimeAbortLevel) = default;
};

class SaveStateAttach final : public svc::IIoCoworker {
    TASTY_SEAT_MEDIATOR(Ui, Io);

public:
    struct Ask {
        TASTY_SEAT_EXEMPT(component);
        proto::SaveStateDecl decl{};
        cores::FolderName folder{};
        cores::FolderName former{};
        PathText rom_path{};
        cores::LoadHint load_hint = cores::LoadHint::None;
        proto::ActKey act{};
    };

    using AskInbox = xthread::Inbox<Ask, 2, xthread::EventFdKick, SeatTag::Main, SeatTag::Ui>;

    struct PrimeOrder {
        TASTY_SEAT_MEDIATOR(Any, Any);
        proto::SaveStateDecl decl{};
        cores::FolderName folder{};
        cores::FolderName former{};
        PathText rom_path{};
        cores::LoadHint load_hint = cores::LoadHint::None;
        bool ok = false;
        bool aborted = false;
        PrimeAbortLevel abort_at{};
        Error err{Errc::io, infra::kNoSite, 0};
    };

    using Chan = xthread::LoanChannel<PrimeOrder, 1, SeatTag::Ui, SeatTag::Io>;

    struct Wiring {
        AskInbox& asks;
        SaveStateFactsCell& facts;
        cores::SaveCopyCell& copy;
        const svc::Vfs& vfs;
        const ILoadWindowMap<seat_owner::Io>& map;
        const ILoadWindowMap<seat_owner::Ui>& ui_map;
        hal::FpgaAperture aperture;
        const os::IClock& clock;
        xthread::WakeRef<SeatTag::Io> io_wake;
        infra::OptRef<IEventSink> toast{};
    };

    explicit SaveStateAttach(const Wiring& w) noexcept;

    ~SaveStateAttach() override = default;

    void start() noexcept;

    void tick() noexcept;

    void on_ui_pause() noexcept;

    [[nodiscard]] bool live() const noexcept { return ui_.facts.live; }

    [[nodiscard]] bool maps_slots() const noexcept { return ui_.engine.mapped(); }

    void serve() noexcept override;
    [[nodiscard]] bool idle() const noexcept override;

private:
    class Files final : public proto::link::SaveStateEngine::ISaveStateFiles {
        TASTY_SEAT_MEDIATOR(Ui, Io);

    public:
        explicit Files(const svc::Vfs& vfs) noexcept : vfs_(vfs), card_(vfs) {}

        [[nodiscard]] Ex<std::size_t> read_at(
            std::string_view path,
            proto::FileOffset at,
            std::span<std::byte> dst
        ) override;
        [[nodiscard]] Ex<void> write_all_sync(
            std::string_view path,
            std::span<const std::byte> src
        ) override;

    private:
        const svc::Vfs& vfs_;
        svc::CardWriter card_;
    };

    class IoSlotMap final : public proto::link::SaveStateEngine::ISlotMap {
        TASTY_SEAT_RESIDENT(Io);

    public:
        explicit IoSlotMap(const ILoadWindowMap<seat_owner::Io>& map) noexcept : map_(map) {}

        [[nodiscard]] Ex<hal::FpgaMemory> map(const hal::ApertureRegion& r) override {
            TASTY_SEAT_BODY(IoSlotMap);
            return map_.map(r);
        }

    private:
        const ILoadWindowMap<seat_owner::Io>& map_;
    };

    class UiSlotMap final : public proto::link::SaveStateEngine::ISlotMap {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit UiSlotMap(const ILoadWindowMap<seat_owner::Ui>& map) noexcept : map_(map) {}

        [[nodiscard]] Ex<hal::FpgaMemory> map(const hal::ApertureRegion& r) override {
            TASTY_SEAT_BODY(UiSlotMap);
            return map_.map(r);
        }

    private:
        const ILoadWindowMap<seat_owner::Ui>& map_;
    };

    class CopyNotice final : public proto::link::SaveStateEngine::ISaveToast {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        CopyNotice(cores::SaveCopyCell& copy, infra::OptRef<IEventSink> toast) noexcept
            : copy_(copy),
              toast_(toast) {}

        void on_save(proto::StateSlot slot) override;

        void settle() noexcept;

        void invalidate() noexcept;

    private:
        cores::SaveCopyCell& copy_;
        infra::OptRef<IEventSink> toast_;
        bool raised_ = false;
    };

    void take_ask_(const Ask& ask) noexcept;
    void reap_() noexcept;
    void scan_() noexcept;
    void answer_(bool attached) noexcept;
    void finish_(bool ok, Error err) noexcept;

    AskInbox& asks_;
    SaveStateFactsCell& facts_cell_;
    CopyNotice notice_;
    hal::FpgaAperture aperture_;
    Files files_;
    IoSlotMap io_map_;
    UiSlotMap ui_map_;
    Chan chan_;

    xthread::Telemetry<PrimeAbortLevel, SeatTag::Ui> abort_{};

    struct UiHalf {
        UiHalf(const hal::FpgaAperture& aperture, const os::IClock& clock)
            : engine(aperture, clock) {}

        proto::link::SaveStateEngine engine;
        bool out = false;
        proto::ActKey held{};
        PrimeAbortLevel abort_level{};
        SaveStateFacts facts{};
    } ui_;

    struct IoHalf {
        proto::link::SavePrimer primer;
        Chan::Job job{};
    } io_;
};

}
