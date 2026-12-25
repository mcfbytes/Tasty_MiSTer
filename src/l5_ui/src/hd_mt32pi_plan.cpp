// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_mt32pi_plan.h"

#include <array>

#include "app/hd/page_description.h"
#include "proto/types.h"
#include "ui/build_env.h"
#include "ui/core_cell_mirror.h"
#include "ui/hd_plan_inputs.h"

namespace mister::ui {
namespace {

proto::SubmenuNo mt32_page_of(const HdPlanInputs& in) noexcept {
    return in.arg.submenu_or_root().value_or(proto::kRootSubmenu);
}

infra::OptRef<const app::OptionTable> option_table_of(const HdPlanInputs& in) noexcept {
    if (!in.mirror || mt32_page_of(in) == proto::kRootSubmenu)
        return {};
    return infra::OptRef<const app::OptionTable>{in.mirror->option_table()};
}

constexpr proto::OsdMask kSynth{0x06};
constexpr proto::OsdMask kSynthMt32{0x02};
constexpr proto::OsdMask kSynthSoundFont{0x04};
constexpr proto::OsdMask kRom{0x18};
constexpr proto::OsdMask kFont{0x38};

struct MaskReading {
    proto::OsdMask bits;
    std::string_view text;
};

constexpr std::array<MaskReading, 3> kRoms{
    {{{0x00}, "MT-32 v1"}, {{0x08}, "MT-32 v2"}, {{0x10}, "CM-32L"}}
};
constexpr std::array<MaskReading, 8> kFonts{
    {{{0x00}, "SoundFont 0"},
     {{0x08}, "SoundFont 1"},
     {{0x10}, "SoundFont 2"},
     {{0x18}, "SoundFont 3"},
     {{0x20}, "SoundFont 4"},
     {{0x28}, "SoundFont 5"},
     {{0x30}, "SoundFont 6"},
     {{0x38}, "SoundFont 7"}}
};

std::string_view reading_of(proto::OsdMask field, std::span<const MaskReading> readings) noexcept {
    for (const MaskReading& r : readings)
        if (r.bits == field)
            return r.text;
    return "Unknown";
}

std::string_view current_config(proto::OsdMask mask) noexcept {
    if (mask.only(kSynth) == kSynthMt32)
        return reading_of(mask.only(kRom), kRoms);
    if (mask.only(kSynth) == kSynthSoundFont)
        return reading_of(mask.only(kFont), kFonts);
    return "Unknown";
}

}

void HdMt32PiPlan::CurrentRow::reports(proto::OsdMask mask) noexcept {
    TASTY_SEAT_BODY(CurrentRow);
    mask_ = mask;
}

app::hd::PageDescription::Row HdMt32PiPlan::CurrentRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(CurrentRow);
    app::hd::PageDescription::Row r = app::hd::PageDescription::Row::of(
        app::hd::PageDescription::RowKind::Value,
        "Current Config"
    );
    (void)r.value.assign(current_config(mask_));
    return r;
}

Transition HdMt32PiPlan::CurrentRow::select(const RowCx&) {
    TASTY_SEAT_BODY(CurrentRow);
    return Transition{};
}

HdMt32PiPlan::HdMt32PiPlan(const HdPlanInputs& in)
    : current_(in.env.hdmask),
      table_(
          HdTableRows::Spec{
              .ctx = in.ctx,
              .table = option_table_of(in),
              .page = mt32_page_of(in),
              .env = in.env,
              .mt32_present = in.env.hdmask.intersects(kMt32Present),
              .readout = infra::OptRef<IRow>{current_}
          }
      ) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
}

PageId HdMt32PiPlan::id() const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return PageId::Mt32Pi;
}

std::string_view HdMt32PiPlan::title() const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return "MT32-pi";
}

std::span<const std::reference_wrapper<IRow>> HdMt32PiPlan::rows() const {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.rows();
}

infra::OptRef<IHdRewalk> HdMt32PiPlan::rewalker() {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return infra::OptRef<IHdRewalk>{*this};
}

void HdMt32PiPlan::rewalk(const proto::ItemTable&, const BuildEnv& env) {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    current_.reports(env.hdmask);
}

infra::Tally HdMt32PiPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdMt32PiPlan);
    return table_.refusals();
}

}
