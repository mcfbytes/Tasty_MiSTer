// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/hd/canvas_model.h"
#include "app/hd/hd_help.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "app/hd/row_marks.h"
#include "app/hd/tier_set.h"
#include "infra/message_sum.h"
#include "infra/percent.h"

namespace mister::app::hd {

inline constexpr int kSlintFillScale = 100;
static_assert(infra::Percent::kFull.part_of(kSlintFillScale) == kSlintFillScale);
static_assert(infra::Percent{}.part_of(kSlintFillScale) == 0);

static_assert(infra::ordinal(PageDescription::RowKind::Action) == 0);
static_assert(infra::ordinal(PageDescription::RowKind::Submenu) == 1);
static_assert(infra::ordinal(PageDescription::RowKind::Value) == 2);
static_assert(infra::ordinal(PageDescription::RowKind::Separator) == 3);
static_assert(infra::ordinal(PageDescription::RowKind::Text) == 4);
static_assert(infra::ordinal(PageDescription::RowKind::Bar) == 5);
static_assert(infra::ordinal(PageDescription::RowKind::Toggle) == 6);
static_assert(infra::ordinal(PageDescription::RowKind::Header) == 7);
static_assert(infra::ordinal(PageDescription::RowKind::ReadOut) == 8);

static_assert(infra::ordinal(IconId::None) == 0);
static_assert(infra::ordinal(IconId::Folder) == 1);
static_assert(infra::ordinal(IconId::Archive) == 2);
static_assert(infra::ordinal(IconId::Up) == 3);
static_assert(infra::ordinal(IconId::Recent) == 4);
static_assert(infra::ordinal(IconId::Cores) == 5);
static_assert(infra::ordinal(IconId::Bluetooth) == 6);
static_assert(infra::ordinal(IconId::Settings) == 7);
static_assert(infra::ordinal(IconId::Picture) == 8);
static_assert(infra::ordinal(IconId::Sound) == 9);
static_assert(infra::ordinal(IconId::SoundMuted) == 10);
static_assert(infra::ordinal(IconId::Controller) == 11);
static_assert(infra::ordinal(IconId::Network) == 12);
static_assert(infra::ordinal(IconId::Storage) == 13);
static_assert(infra::ordinal(IconId::MenuPanel) == 14);
static_assert(infra::ordinal(IconId::System) == 15);
static_assert(infra::ordinal(IconId::Status) == 16);
static_assert(infra::ordinal(IconId::Search) == 17);
static_assert(infra::ordinal(IconId::Changes) == 18);
static_assert(infra::ordinal(IconId::Warning) == 19);
static_assert(infra::ordinal(IconId::MarkChanged) == 20);
static_assert(infra::ordinal(IconId::MarkThisCore) == 21);
static_assert(infra::ordinal(IconId::MarkOverridden) == 22);
static_assert(infra::ordinal(IconId::MarkNextCore) == 23);
static_assert(infra::ordinal(IconId::MarkReboot) == 24);
static_assert(infra::ordinal(IconId::MarkNotImplemented) == 25);
static_assert(infra::ordinal(IconId::MarkNotSaved) == 26);
static_assert(infra::ordinal(IconId::MarkUnsaved) == 27);

static_assert(infra::ordinal(RowMarks::Mark::Changed) == 0);
static_assert(
    infra::ordinal(IconId::MarkChanged) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::Changed)
);
static_assert(infra::ordinal(RowMarks::Mark::ThisCore) == 1);
static_assert(
    infra::ordinal(IconId::MarkThisCore) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::ThisCore)
);
static_assert(infra::ordinal(RowMarks::Mark::Overridden) == 2);
static_assert(
    infra::ordinal(IconId::MarkOverridden) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::Overridden)
);
static_assert(infra::ordinal(RowMarks::Mark::NextCore) == 3);
static_assert(
    infra::ordinal(IconId::MarkNextCore) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::NextCore)
);
static_assert(infra::ordinal(RowMarks::Mark::Reboot) == 4);
static_assert(
    infra::ordinal(IconId::MarkReboot) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::Reboot)
);
static_assert(infra::ordinal(RowMarks::Mark::NotImplemented) == 5);
static_assert(
    infra::ordinal(IconId::MarkNotImplemented) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::NotImplemented)
);
static_assert(infra::ordinal(RowMarks::Mark::NotSaved) == 6);
static_assert(
    infra::ordinal(IconId::MarkNotSaved) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::NotSaved)
);
static_assert(infra::ordinal(RowMarks::Mark::Unsaved) == 7);
static_assert(
    infra::ordinal(IconId::MarkUnsaved) - infra::ordinal(IconId::MarkChanged)
    == infra::ordinal(RowMarks::Mark::Unsaved)
);

static_assert(infra::ordinal(RowTier::Place) == 0);
static_assert(infra::ordinal(RowTier::Verb) == 1);
static_assert(infra::ordinal(RowTier::Shelf) == 2);

static_assert(infra::ordinal(HdHelp::Glyph::None) == 0);
static_assert(infra::ordinal(HdHelp::Glyph::North) == 1);
static_assert(infra::ordinal(HdHelp::Glyph::East) == 2);
static_assert(infra::ordinal(HdHelp::Glyph::South) == 3);
static_assert(infra::ordinal(HdHelp::Glyph::West) == 4);
static_assert(infra::ordinal(HdHelp::Glyph::DpadLr) == 5);

static_assert(infra::ordinal(HdOsdStatus::Badge::Unknown) == 0);
static_assert(infra::ordinal(HdOsdStatus::Badge::Running) == 1);
static_assert(infra::ordinal(HdOsdStatus::Badge::Paused) == 2);

static_assert(infra::ordinal(PageDescription::Shape::List) == 0);
static_assert(infra::ordinal(PageDescription::Shape::Choice) == 1);
static_assert(infra::ordinal(PageDescription::Shape::Loading) == 2);
static_assert(infra::ordinal(PageDescription::Shape::Canvas) == 3);
static_assert(infra::ordinal(PageDescription::Confirm::South) == 0);
static_assert(infra::ordinal(PageDescription::Confirm::East) == 1);

static_assert(infra::ordinal(CanvasModel::Kind::None) == 0);
static_assert(infra::ordinal(CanvasModel::Kind::PadPrompt) == 1);
static_assert(infra::ordinal(CanvasModel::Kind::Tester) == 2);

static_assert(infra::ordinal(PadPart::None) == 0);
static_assert(infra::ordinal(PadPart::DpadUp) == 1);
static_assert(infra::ordinal(PadPart::DpadDown) == 2);
static_assert(infra::ordinal(PadPart::DpadLeft) == 3);
static_assert(infra::ordinal(PadPart::DpadRight) == 4);
static_assert(infra::ordinal(PadPart::South) == 5);
static_assert(infra::ordinal(PadPart::East) == 6);
static_assert(infra::ordinal(PadPart::West) == 7);
static_assert(infra::ordinal(PadPart::North) == 8);
static_assert(infra::ordinal(PadPart::L1) == 9);
static_assert(infra::ordinal(PadPart::R1) == 10);
static_assert(infra::ordinal(PadPart::L2) == 11);
static_assert(infra::ordinal(PadPart::R2) == 12);
static_assert(infra::ordinal(PadPart::Select) == 13);
static_assert(infra::ordinal(PadPart::Start) == 14);
static_assert(infra::ordinal(PadPart::Menu) == 15);
static_assert(infra::ordinal(PadPart::LeftStick) == 16);
static_assert(infra::ordinal(PadPart::RightStick) == 17);
static_assert(infra::ordinal(PadPart::kCount) == 18);
static_assert(CanvasModel::kBars == 6);

}
