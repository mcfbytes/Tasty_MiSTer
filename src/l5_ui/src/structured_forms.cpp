// SPDX-License-Identifier: GPL-3.0-or-later
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "infra/ascii.h"
#include "infra/ordinal_rows.h"
#include "ui/settings/entry_form.h"
#include "ui/settings/modeline_form.h"
#include "ui/settings/pair_form.h"

namespace mister::ui {
namespace {

using svc::SettingNumber;
using svc::SettingStep;
using F = StructuredField;
using At = ModelineForm::At;

constexpr char kPairSeparator = ':';
constexpr char kListSeparator = ',';
constexpr std::string_view kCvtFlag = "cvt";
constexpr char kNegativePolarity = '-';
constexpr std::string_view kIdPrefix = "0x";
constexpr std::string_view kEntrySeparator = ", ";

constexpr std::array<std::string_view, 2> kModeForms{"Calculated", "Full timing"};
constexpr std::array<std::string_view, 2> kTimingWords{"CVT-RB", "CVT"};
constexpr std::array<std::string_view, 2> kHsyncWords{"+hsync", "-hsync"};
constexpr std::array<std::string_view, 2> kVsyncWords{"+vsync", "-vsync"};

constexpr SettingNumber kFirstWord{};
constexpr SettingNumber kSecondWord{1};

constexpr F kAspectWidth{
    .label = "Width",
    .value = SettingNumber{16},
    .low = SettingNumber{1},
    .high = SettingNumber{0x0FFF}
};
constexpr F kAspectHeight{
    .label = "Height",
    .value = SettingNumber{9},
    .low = SettingNumber{1},
    .high = SettingNumber{0x0FFF}
};

struct ModelineRow {
    At at;
    F field;
};

constexpr std::array<ModelineRow, infra::ordinal(At::kCount)> kModelineRows{{
    {.at = At::Form, .field = {.label = "Form", .high = kSecondWord, .words = kModeForms}},
    {.at = At::Width,
     .field =
         {.label = "Width",
          .value = SettingNumber{1920},
          .low = SettingNumber{160},
          .high = SettingNumber{8192},
          .step = SettingStep{8}}},
    {.at = At::Height,
     .field =
         {.label = "Height",
          .value = SettingNumber{1080},
          .low = SettingNumber{120},
          .high = SettingNumber{4320},
          .step = SettingStep{8}}},
    {.at = At::Refresh,
     .field =
         {.label = "Refresh (Hz)",
          .value = SettingNumber{60},
          .low = SettingNumber{24},
          .high = SettingNumber{240}}},
    {.at = At::Timing, .field = {.label = "Timing", .high = kSecondWord, .words = kTimingWords}},
    {.at = At::HActive,
     .field =
         {.label = "Horizontal active",
          .value = SettingNumber{1920},
          .low = SettingNumber{160},
          .high = SettingNumber{8192},
          .step = SettingStep{8}}},
    {.at = At::HFront,
     .field =
         {.label = "Horizontal front porch",
          .value = SettingNumber{88},
          .high = SettingNumber{1024}}},
    {.at = At::HSync,
     .field =
         {.label = "Horizontal sync",
          .value = SettingNumber{44},
          .low = SettingNumber{1},
          .high = SettingNumber{1024}}},
    {.at = At::HBack,
     .field =
         {.label = "Horizontal back porch",
          .value = SettingNumber{148},
          .high = SettingNumber{1024}}},
    {.at = At::VActive,
     .field =
         {.label = "Vertical active",
          .value = SettingNumber{1080},
          .low = SettingNumber{120},
          .high = SettingNumber{4320},
          .step = SettingStep{8}}},
    {.at = At::VFront,
     .field =
         {.label = "Vertical front porch", .value = SettingNumber{4}, .high = SettingNumber{512}}},
    {.at = At::VSync,
     .field =
         {.label = "Vertical sync",
          .value = SettingNumber{5},
          .low = SettingNumber{1},
          .high = SettingNumber{512}}},
    {.at = At::VBack,
     .field =
         {.label = "Vertical back porch", .value = SettingNumber{36}, .high = SettingNumber{512}}},
    {.at = At::Clock,
     .field =
         {.label = "Pixel clock (kHz)",
          .value = SettingNumber{148500},
          .low = SettingNumber{10000},
          .high = SettingNumber{600000},
          .step = SettingStep{250}}},
    {.at = At::HPolarity,
     .field = {.label = "Horizontal sync polarity", .high = kSecondWord, .words = kHsyncWords}},
    {.at = At::VPolarity,
     .field = {.label = "Vertical sync polarity", .high = kSecondWord, .words = kVsyncWords}},
}};
static_assert(
    infra::rows_are_ordinal<infra::ordinal(At::kCount)>(kModelineRows, &ModelineRow::at),
    "kModelineRows: one row per At, each naming its own At"
);

constexpr std::array<At, 3> kCalculatedOrder{At::Width, At::Height, At::Refresh};
constexpr std::array<At, 9> kFullOrder{
    At::HActive,
    At::HFront,
    At::HSync,
    At::HBack,
    At::VActive,
    At::VFront,
    At::VSync,
    At::VBack,
    At::Clock
};

constexpr std::array<At, 2> kFullPolarities{At::HPolarity, At::VPolarity};

constexpr F kVendorId{.label = "Vendor id", .high = SettingNumber{0xFFFF}, .hex = true};
constexpr F kProductId{.label = "Product id", .high = SettingNumber{0xFFFF}, .hex = true};
constexpr F kRadius{
    .label = "Radius",
    .value = SettingNumber{25},
    .low = SettingNumber{1},
    .high = SettingNumber{127}
};

std::vector<std::string_view> tokens(std::string_view text, char sep) {
    std::vector<std::string_view> out;
    for (;;) {
        const std::size_t at = text.find(sep);
        out.push_back(infra::trim_matches(text.substr(0, at), infra::ascii_blank));
        if (at == std::string_view::npos)
            return out;
        text.remove_prefix(at + 1);
    }
}

}

PairForm::PairForm(std::string_view current) : fields_{kAspectWidth, kAspectHeight} {
    TASTY_SEAT_BODY(PairForm);
    const std::vector<std::string_view> t = tokens(current, kPairSeparator);
    if (t.size() < fields_.size())
        return;
    auto& [width, height] = fields_;
    width.load(t.front());
    if (t.size() == fields_.size())
        height.load(t.back());
}

RowSpan<StructuredField> PairForm::fields() noexcept {
    TASTY_SEAT_BODY(PairForm);
    return RowSpan<StructuredField>{fields_};
}

RowSpan<const StructuredField> PairForm::fields() const noexcept {
    TASTY_SEAT_BODY(PairForm);
    return RowSpan<const StructuredField>{fields_};
}

std::optional<svc::SettingValue> PairForm::compose() const {
    TASTY_SEAT_BODY(PairForm);
    const auto& [width, height] = fields_;
    return svc::SettingValue::text(width.ini_text() + kPairSeparator + height.ini_text());
}

ModelineForm::ModelineForm(std::string_view current) {
    TASTY_SEAT_BODY(ModelineForm);
    for (std::size_t i = 0; i < fields_.size(); ++i)
        fields_[i] = kModelineRows[i].field;
    load(current);
}

RowSpan<StructuredField> ModelineForm::fields() noexcept {
    TASTY_SEAT_BODY(ModelineForm);
    return RowSpan<StructuredField>{fields_};
}

RowSpan<const StructuredField> ModelineForm::fields() const noexcept {
    TASTY_SEAT_BODY(ModelineForm);
    return RowSpan<const StructuredField>{fields_};
}

StructuredField& ModelineForm::f(At at) noexcept {
    TASTY_SEAT_BODY(ModelineForm);
    return fields_[infra::ordinal(at)];
}

const StructuredField& ModelineForm::f(At at) const noexcept {
    TASTY_SEAT_BODY(ModelineForm);
    return fields_[infra::ordinal(at)];
}

bool ModelineForm::calculated() const noexcept {
    TASTY_SEAT_BODY(ModelineForm);
    return f(At::Form).value == kFirstWord;
}

bool ModelineForm::shown(RowIndex at) const noexcept {
    TASTY_SEAT_BODY(ModelineForm);
    const RowIndex form = RowIndex::truncating(infra::ordinal(At::Form));
    if (at == form)
        return true;
    const RowRange calc_fields{
        RowIndex::truncating(infra::ordinal(At::Width)),
        RowCount::truncating(infra::ordinal(At::HActive) - infra::ordinal(At::Width))
    };
    return calc_fields.contains(at) == calculated();
}

std::optional<svc::SettingValue> ModelineForm::compose() const {
    TASTY_SEAT_BODY(ModelineForm);
    std::string text;
    const auto put = [&](At at) {
        if (!text.empty())
            text += kListSeparator;
        text += f(at).ini_text();
    };
    if (calculated()) {
        for (const At at : kCalculatedOrder)
            put(at);
        if (f(At::Timing).value == kSecondWord)
            text.append(1, kListSeparator).append(kCvtFlag);
    } else {
        for (const At at : kFullOrder)
            put(at);
        for (const At at : kFullPolarities)
            text.append(1, kListSeparator).append(f(at).word());
    }
    return svc::SettingValue::text(text);
}

void ModelineForm::load(std::string_view current) {
    TASTY_SEAT_BODY(ModelineForm);
    const std::vector<std::string_view> t = tokens(current, kListSeparator);
    if (t.size() >= kFullOrder.size()) {
        f(At::Form).value = kSecondWord;
        for (std::size_t i = 0; i < kFullOrder.size(); ++i)
            f(kFullOrder[i]).load(t[i]);
        for (std::size_t i = 0; i < kFullPolarities.size(); ++i) {
            const std::size_t at = kFullOrder.size() + i;
            if (at < t.size() && t[at].starts_with(kNegativePolarity))
                f(kFullPolarities[i]).value = kSecondWord;
        }
    } else if (t.size() >= kCalculatedOrder.size()) {
        for (std::size_t i = 0; i < kCalculatedOrder.size(); ++i)
            f(kCalculatedOrder[i]).load(t[i]);
        const std::size_t flag = kCalculatedOrder.size();
        if (flag < t.size() && t[flag] == kCvtFlag)
            f(At::Timing).value = kSecondWord;
    }
}

EntryForm::EntryForm(Addable addable) : fields_{kVendorId, kProductId, kRadius}, addable_(addable) {
    TASTY_SEAT_BODY(EntryForm);
}

RowSpan<StructuredField> EntryForm::fields() noexcept {
    TASTY_SEAT_BODY(EntryForm);
    if (addable_ == Addable::No)
        return {};
    return RowSpan<StructuredField>{fields_};
}

RowSpan<const StructuredField> EntryForm::fields() const noexcept {
    TASTY_SEAT_BODY(EntryForm);
    if (addable_ == Addable::No)
        return {};
    return RowSpan<const StructuredField>{fields_};
}

std::optional<svc::SettingValue> EntryForm::compose() const {
    TASTY_SEAT_BODY(EntryForm);
    const auto& [vendor, product, radius] = fields_;
    std::string text{kIdPrefix};
    text += vendor.ini_text();
    text += product.ini_text();
    text += kEntrySeparator;
    text += radius.ini_text();
    return svc::SettingValue::text(text);
}

}
