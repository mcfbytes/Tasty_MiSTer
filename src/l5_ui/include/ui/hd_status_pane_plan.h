// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "app/ini_problems.h"
#include "infra/decimal_text.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/connect/net_view.h"
#include "ui/connect_demand.h"
#include "ui/footnote.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_slot_row.h"
#include "ui/hd_slots.h"
#include "ui/privacy_mask.h"
#include "ui/row.h"
#include "ui/slot_id.h"
#include "ui/slot_range.h"
#include "ui/status_pane.h"
#include "ui/transition.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdStatusPanePlan final : public IHdPlan, private IHdSlots {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdStatusPanePlan(const HdPlanInputs& in, StatusPane pane);
    HdStatusPanePlan(const HdStatusPanePlan&) = delete;
    HdStatusPanePlan& operator=(const HdStatusPanePlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;
    [[nodiscard]] ConnectDemand connect_demand() const override;
    [[nodiscard]] Footnote footnote(const IRow& focused) const override;

private:
    enum class NetItem : std::uint8_t {
        Name,
        None,
        Header,
        Link,
        Address,
        Ipv6,
        Ipv6More,
        Mac,
        Gateway,
        From,
        Lease,
        Dns,
    };
    enum class DrvItem : std::uint8_t {
        Root,
        Fallback,
        CardHeader,
        CardSize,
        CardName,
        CardMaker,
        MountHeader,
        Device,
        MountedAt,
        Format,
        Size,
        Free,
        Games,
    };
    enum class SysItem : std::uint8_t {
        Firmware,
        Board,
        Linux,
        Kernel,
        RealTime,
        Sdram,
        Uptime,
        CpuLoad,
        CpuSpeed,
        Memory,
        FirmwareMemory,
    };
    enum class VidItem : std::uint8_t {
        Core,
        Output,
        Display,
        Vrr,
        Hdr,
        Range,
        Direct,
        Filter,
        Transmitter,
    };
    enum class SndItem : std::uint8_t { Rate, Volume, Core, Mute, Filter };
    enum class IniItem : std::uint8_t { List, Unreadable, Error, Finding, Dropped };
    enum class LnkItem : std::uint8_t {
        State,
        StaleSteps,
        StartDrops,
        Abandons,
        RefusedEdges,
        RefusedSteps,
        BlockErrors,
        BlockExpired,
        StatusRefusals,
        OffLinkOps,
        RoundTiming,
        RingDrops,
        Deadlines,
        Heartbeat,
        SlowRounds,
    };
    enum class RenItem : std::uint8_t {
        State,
        Failure,
        FrameRate,
        Skipped,
        Render,
        Copy,
        Panel,
        Slots,
        LowLatency,
    };

    using Item = std::
        variant<NetItem, DrvItem, SysItem, VidItem, SndItem, IniItem, LnkItem, RenItem>;
    static_assert(std::variant_size_v<Item> == infra::ordinal(StatusPane::kCount));

    struct PaneUnit {
        std::size_t v = 0;

        [[nodiscard]] infra::DecimalText number() const noexcept {
            return infra::DecimalText{v + 1};
        }

        [[nodiscard]] constexpr bool below(std::size_t n) const noexcept { return v < n; }

        friend constexpr bool operator==(PaneUnit, PaneUnit) = default;
    };

    struct Entry {
        Item item;
        PaneUnit unit{};
    };

    struct Line {
        app::hd::PageDescription::RowKind kind = app::hd::PageDescription::RowKind::Value;
        std::string label{};
        std::string value{};
        app::hd::IconId value_icon = app::hd::IconId::None;
        std::optional<PrivateKind> private_kind{};
    };

    [[nodiscard]] bool slot_shown(SlotId slot) const override;
    [[nodiscard]] app::hd::PageDescription::Row slot_describe(SlotId slot) const override;
    Transition slot_select(SlotId slot) override;

    void add_(Item item, PaneUnit unit = PaneUnit{0});
    void build_network_();
    void build_drives_();
    void build_system_();
    void build_video_();
    void build_sound_();
    void build_link_();
    void build_renderer_();
    void build_ini_();

    [[nodiscard]] bool visible_(const Entry& entry) const;
    [[nodiscard]] bool network_shown_(NetItem item, PaneUnit unit) const;
    [[nodiscard]] bool drives_shown_(DrvItem item, PaneUnit unit) const;
    [[nodiscard]] bool system_shown_(SysItem item, PaneUnit unit) const;
    [[nodiscard]] bool renderer_shown_(RenItem item) const;
    [[nodiscard]] bool ini_shown_(IniItem item, PaneUnit unit) const;
    [[nodiscard]] Line line_(const Entry& entry) const;
    [[nodiscard]] Line network_line_(NetItem item, PaneUnit unit) const;
    [[nodiscard]] Line drives_line_(DrvItem item, PaneUnit unit) const;
    [[nodiscard]] Line system_line_(SysItem item, PaneUnit unit) const;
    [[nodiscard]] Line video_line_(VidItem item) const;
    [[nodiscard]] Line sound_line_(SndItem item) const;
    [[nodiscard]] Line link_line_(LnkItem item) const;
    [[nodiscard]] Line renderer_line_(RenItem item) const;
    [[nodiscard]] Line ini_line_(IniItem item, PaneUnit unit) const;

    [[nodiscard]] infra::OptRef<const app::HostVitals> vitals_() const;
    [[nodiscard]] infra::OptRef<const svc::connect::NetView> net_() const;
    [[nodiscard]] bool port_wired_() const;

    [[nodiscard]] const app::IniProblems* ini_problems_() const;

    [[nodiscard]] std::string unanswered_(bool may_arrive) const;

    PageContext& ctx_;
    StatusPane pane_;
    StatusWait wait_;
    std::vector<Entry> entries_;
    SlotRange all_;

    std::bitset<MenuMask::kBits> revealed_{};
    std::deque<HdSlotRow> slots_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
