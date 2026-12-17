// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/filter_row.h"

#include <optional>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/video_filter_desk.h"
#include "infra/opt_ref.h"
#include "ui/audio_filter_rows.h"
#include "ui/browser_session.h"
#include "ui/filter_rows/filter_gamma_file_row.h"
#include "ui/filter_rows/filter_gamma_row.h"
#include "ui/filter_rows/filter_mask_file_row.h"
#include "ui/filter_rows/filter_mask_row.h"
#include "ui/filter_rows/filter_preset_row.h"
#include "ui/filter_rows/filter_reset_row.h"
#include "ui/filter_rows/filter_slot_file_row.h"
#include "ui/filter_rows/filter_slot_mode_row.h"
#include "ui/osd_tree.h"
#include "ui/types.h"

namespace mister::ui {

namespace {

using Request = BrowserSession::Request;
using Desk = app::VideoFilterDesk;

constexpr std::string_view kFromFile = "From file";
constexpr std::string_view kOn = "On";
constexpr std::string_view kOff = "Off";
constexpr std::string_view kPresetExt = "INI";

}

bool FilterRow::greyed(infra::OptRef<const Desk> desk) const {
    TASTY_SEAT_BODY(FilterRow);
    return !desk || on_greyed(*desk);
}

std::string_view FilterRow::value(infra::OptRef<const Desk> desk) const {
    TASTY_SEAT_BODY(FilterRow);
    if (const std::optional<std::string_view> name = on_file(desk))
        return filter_file_value(*name);
    return on_value(desk);
}

std::optional<std::string_view> FilterRow::file(infra::OptRef<const Desk> desk) const {
    TASTY_SEAT_BODY(FilterRow);
    return on_file(desk);
}

app::hd::PageDescription::Row FilterRow::describe(infra::OptRef<const Desk> desk) const {
    TASTY_SEAT_BODY(FilterRow);
    app::hd::PageDescription::Row row{};
    row.kind = kind_;
    (void)row.label.assign(label_);
    (void)row.value.assign(value(desk));
    row.enabled = !greyed(desk);
    row.steps = kind_ == RowKind::Value;
    return row;
}

bool FilterRow::stock_select(const Desk& desk) const {
    TASTY_SEAT_BODY(FilterRow);
    return on_stock_select(desk);
}

bool FilterRow::stock_step(const Desk& desk, OsdTree tree) const {
    TASTY_SEAT_BODY(FilterRow);
    return on_stock_step(desk, tree);
}

std::optional<Request> FilterRow::select(Desk& desk) const {
    TASTY_SEAT_BODY(FilterRow);
    std::optional<Request> req = on_select(desk);
    if (req) {
        req->scan.include_dirs = true;
        req->policy.text_defaults = true;
    }
    return req;
}

void FilterRow::step(Desk& desk, CycleDir dir) const {
    TASTY_SEAT_BODY(FilterRow);
    on_step(desk, dir == CycleDir::Next ? Desk::FileStep::Next : Desk::FileStep::Prev);
}

bool FilterRow::store(Desk& desk, std::string_view path) const {
    TASTY_SEAT_BODY(FilterRow);
    return on_store(desk, path);
}

std::string_view FilterRow::on_value(infra::OptRef<const Desk>) const {
    return {};
}

std::optional<std::string_view> FilterRow::on_file(infra::OptRef<const Desk>) const {
    return std::nullopt;
}

bool FilterRow::on_store(Desk&, std::string_view) const {
    return false;
}

bool FilterPresetRow::on_greyed(const Desk&) const {
    return false;
}

bool FilterPresetRow::on_stock_select(const Desk&) const {
    return true;
}

bool FilterPresetRow::on_stock_step(const Desk&, OsdTree) const {
    return false;
}

std::optional<Request> FilterPresetRow::on_select(Desk& desk) const {
    Request req;
    req.start_path = desk.preset_picker_start();
    req.extensions = kPresetExt;
    return req;
}

void FilterPresetRow::on_step(Desk&, Desk::FileStep) const {}

bool FilterPresetRow::on_store(Desk& desk, std::string_view path) const {
    desk.load_preset(path);
    return true;
}

bool FilterSlotModeRow::on_greyed(const Desk& desk) const {
    const bool dv = desk.direct_video();
    if (slot_ == Desk::VFilter::Horz)
        return dv;
    return dv || !desk.slot_mode(Desk::VFilter::Horz).enabled();
}

std::string_view FilterSlotModeRow::on_value(infra::OptRef<const Desk> desk) const {
    return desk && desk->slot_mode(slot_).enabled() ? kFromFile : off_;
}

bool FilterSlotModeRow::on_stock_select(const Desk& desk) const {
    return !on_greyed(desk);
}

bool FilterSlotModeRow::on_stock_step(const Desk& desk, OsdTree tree) const {
    return tree == OsdTree::Hd && !on_greyed(desk);
}

std::optional<Request> FilterSlotModeRow::on_select(Desk& desk) const {
    desk.toggle_slot(slot_);
    return std::nullopt;
}

void FilterSlotModeRow::on_step(Desk& desk, Desk::FileStep) const {
    desk.toggle_slot(slot_);
}

bool FilterSlotFileRow::on_greyed(const Desk& desk) const {
    const bool horz = desk.slot_mode(Desk::VFilter::Horz).enabled();
    const bool dir = desk.dir_present(Desk::FilterDir::Video);
    if (slot_ == Desk::VFilter::Horz)
        return !horz || !dir;
    return !desk.slot_mode(slot_).enabled() || !horz || !dir || desk.direct_video();
}

std::optional<std::string_view> FilterSlotFileRow::on_file(infra::OptRef<const Desk> desk) const {
    return desk ? desk->slot_file(slot_) : std::string_view{};
}

bool FilterSlotFileRow::on_stock_select(const Desk& desk) const {
    return desk.slot_mode(Desk::VFilter::Horz).enabled();
}

bool FilterSlotFileRow::on_stock_step(const Desk& desk, OsdTree) const {
    return desk.slot_mode(Desk::VFilter::Horz).enabled() && desk.slot_mode(slot_).enabled();
}

std::optional<Request> FilterSlotFileRow::on_select(Desk& desk) const {
    Request req;
    req.start_path = desk.picker_start(Desk::FilterDir::Video, desk.slot_file(slot_));
    return req;
}

void FilterSlotFileRow::on_step(Desk& desk, Desk::FileStep to) const {
    desk.step_slot_file(slot_, to);
}

bool FilterSlotFileRow::on_store(Desk& desk, std::string_view path) const {
    desk.set_slot_file(slot_, Desk::files_of(Desk::FilterDir::Video).strip(path));
    return true;
}

bool FilterGammaRow::on_greyed(const Desk& desk) const {
    return desk.gamma_state() == Desk::GammaState::Unsupported;
}

std::string_view FilterGammaRow::on_value(infra::OptRef<const Desk> desk) const {
    return desk && desk->gamma_state() == Desk::GammaState::On ? kOn : kOff;
}

bool FilterGammaRow::on_stock_select(const Desk& desk) const {
    return !on_greyed(desk);
}

bool FilterGammaRow::on_stock_step(const Desk& desk, OsdTree tree) const {
    return tree == OsdTree::Hd && !on_greyed(desk);
}

std::optional<Request> FilterGammaRow::on_select(Desk& desk) const {
    desk.toggle_gamma();
    return std::nullopt;
}

void FilterGammaRow::on_step(Desk& desk, Desk::FileStep) const {
    desk.toggle_gamma();
}

bool FilterGammaFileRow::on_greyed(const Desk& desk) const {
    return desk.gamma_state() != Desk::GammaState::On || !desk.dir_present(Desk::FilterDir::Gamma);
}

std::optional<std::string_view> FilterGammaFileRow::on_file(infra::OptRef<const Desk> desk) const {
    return desk ? desk->gamma_curve() : std::string_view{};
}

bool FilterGammaFileRow::on_stock_select(const Desk& desk) const {
    return desk.gamma_state() == Desk::GammaState::On;
}

bool FilterGammaFileRow::on_stock_step(const Desk& desk, OsdTree) const {
    return desk.gamma_state() == Desk::GammaState::On;
}

std::optional<Request> FilterGammaFileRow::on_select(Desk& desk) const {
    Request req;
    req.start_path = desk.picker_start(Desk::FilterDir::Gamma, desk.gamma_curve());
    return req;
}

void FilterGammaFileRow::on_step(Desk& desk, Desk::FileStep to) const {
    desk.step_gamma_curve(to);
}

bool FilterGammaFileRow::on_store(Desk& desk, std::string_view path) const {
    desk.set_gamma_curve(Desk::files_of(Desk::FilterDir::Gamma).strip(path));
    return true;
}

bool FilterMaskRow::on_greyed(const Desk& desk) const {
    return !desk.mask_mode().has_value();
}

std::string_view FilterMaskRow::on_value(infra::OptRef<const Desk> desk) const {
    const std::optional<Desk::MaskMode> m = desk ? desk->mask_mode()
                                                 : std::optional<Desk::MaskMode>{};
    return Desk::mask_label(m.value_or(Desk::MaskMode::None));
}

bool FilterMaskRow::on_stock_select(const Desk& desk) const {
    return desk.mask_mode().has_value();
}

bool FilterMaskRow::on_stock_step(const Desk& desk, OsdTree) const {
    return desk.mask_mode().has_value();
}

std::optional<Request> FilterMaskRow::on_select(Desk& desk) const {
    desk.step_mask_mode(Desk::FileStep::Next);
    return std::nullopt;
}

void FilterMaskRow::on_step(Desk& desk, Desk::FileStep to) const {
    desk.step_mask_mode(to);
}

bool FilterMaskFileRow::on_greyed(const Desk& desk) const {
    const std::optional<Desk::MaskMode> m = desk.mask_mode();
    return !m || *m == Desk::MaskMode::None || !desk.dir_present(Desk::FilterDir::ShadowMask);
}

std::optional<std::string_view> FilterMaskFileRow::on_file(infra::OptRef<const Desk> desk) const {
    return desk ? desk->mask_file() : std::string_view{};
}

bool FilterMaskFileRow::on_stock_select(const Desk& desk) const {
    const std::optional<Desk::MaskMode> m = desk.mask_mode();
    return m && *m != Desk::MaskMode::None;
}

bool FilterMaskFileRow::on_stock_step(const Desk& desk, OsdTree) const {
    return on_stock_select(desk);
}

std::optional<Request> FilterMaskFileRow::on_select(Desk& desk) const {
    Request req;
    req.start_path = desk.picker_start(Desk::FilterDir::ShadowMask, desk.mask_file());
    return req;
}

void FilterMaskFileRow::on_step(Desk& desk, Desk::FileStep to) const {
    desk.step_mask_file(to);
}

bool FilterMaskFileRow::on_store(Desk& desk, std::string_view path) const {
    desk.set_mask_file(Desk::files_of(Desk::FilterDir::ShadowMask).strip(path));
    return true;
}

bool FilterResetRow::on_greyed(const Desk&) const {
    return false;
}

bool FilterResetRow::on_stock_select(const Desk&) const {
    return true;
}

bool FilterResetRow::on_stock_step(const Desk&, OsdTree) const {
    return false;
}

std::optional<Request> FilterResetRow::on_select(Desk& desk) const {
    desk.reset_to_defaults();
    return std::nullopt;
}

void FilterResetRow::on_step(Desk&, Desk::FileStep) const {}

namespace {

using Id = FilterRow::Id;
using VFilter = Desk::VFilter;

constinit const FilterPresetRow kPreset{Id::Preset, "Load preset"};
constinit const FilterSlotModeRow
    kHorzMode{Id::HorzMode, "Horz filter", VFilter::Horz, "NearNeighbour"};
constinit const FilterSlotFileRow kHorzFile{Id::HorzFile, "Horz filter file", VFilter::Horz};
constinit const FilterSlotModeRow
    kVertMode{Id::VertMode, "Vert filter", VFilter::Vert, "Same as Horz"};
constinit const FilterSlotFileRow kVertFile{Id::VertFile, "Vert filter file", VFilter::Vert};
constinit const FilterSlotModeRow
    kScanMode{Id::ScanMode, "Scan filter", VFilter::Scanlines, "Same as Vert"};
constinit const FilterSlotFileRow kScanFile{Id::ScanFile, "Scan filter file", VFilter::Scanlines};
constinit const FilterSlotModeRow
    kIntlMode{Id::IntlMode, "Intl filter", VFilter::Ilace, "Same as Horz"};
constinit const FilterSlotFileRow kIntlFile{Id::IntlFile, "Intl filter file", VFilter::Ilace};
constinit const FilterGammaRow kGamma{Id::Gamma, "Gamma correction"};
constinit const FilterGammaFileRow kGammaFile{Id::GammaFile, "Gamma curve"};
constinit const FilterMaskRow kMask{Id::Mask, "Shadow mask"};
constinit const FilterMaskFileRow kMaskFile{Id::MaskFile, "Shadow mask file"};
constinit const FilterResetRow kReset{Id::Reset, "Reset to defaults"};

}

const FilterRow& FilterRow::of(Id id) noexcept {
    switch (id) {
        case Id::Preset:
            return kPreset;
        case Id::HorzMode:
            return kHorzMode;
        case Id::HorzFile:
            return kHorzFile;
        case Id::VertMode:
            return kVertMode;
        case Id::VertFile:
            return kVertFile;
        case Id::ScanMode:
            return kScanMode;
        case Id::ScanFile:
            return kScanFile;
        case Id::IntlMode:
            return kIntlMode;
        case Id::IntlFile:
            return kIntlFile;
        case Id::Gamma:
            return kGamma;
        case Id::GammaFile:
            return kGammaFile;
        case Id::Mask:
            return kMask;
        case Id::MaskFile:
            return kMaskFile;
        case Id::Reset:
            return kReset;
    }
    return kPreset;
}

}
