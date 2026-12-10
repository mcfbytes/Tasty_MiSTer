// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/trial_overlay.h"

#include <array>
#include <span>
#include <string_view>
#include <utility>

#include "infra/message_sum.h"
#include "svc/config/ini_document.h"
#include "svc/config/setting_read.h"
#include "svc/config/setting_traits.h"

namespace mister::app {
namespace {

constexpr std::string_view kGlobalHeader = "[MiSTer]\n";
constexpr char kAssign = '=';
constexpr char kLineEnd = '\n';
constexpr std::string_view kOff = "0";

constexpr auto kModeKeys = std::to_array<svc::SettingId>(
    {svc::SettingId::VideoMode, svc::SettingId::VideoModePal, svc::SettingId::VideoModeNtsc}
);

[[nodiscard]] std::span<const svc::SettingId> removed_with(const svc::IniEdit& edit) noexcept {
    if (edit.id == svc::SettingId::VideoMode)
        return kModeKeys;
    return std::span<const svc::SettingId>(&edit.id, 1);
}

[[nodiscard]] TrialOverlay::Entry entry_of(svc::SettingId id, std::string_view text) noexcept {
    TrialOverlay::Entry e{.id = id};
    if (!e.text.assign(text))
        e.text = svc::SettingValueText{};
    return e;
}

}

bool TrialOverlay::begin_trial(const svc::IniEdit& edit, os::Deadline backstop) {
    TASTY_SEAT_BODY(TrialOverlay);
    using Kind = svc::SettingEdit::Kind;
    if (infra::ordinal(edit.id) >= svc::kSettingCount)
        return false;
    std::vector<Entry> entries;
    std::vector<svc::IniEdit> asked;
    switch (edit.edit.kind()) {
        case Kind::Assign: {
            const std::optional<svc::SettingValue> value = edit.edit.value();
            if (!value)
                return false;
            const auto text = svc::ini_value_text(edit.id, *value);
            if (!text)
                return false;
            entries.push_back(Entry{.id = edit.id, .text = *text});
            asked.push_back(edit);
            break;
        }
        case Kind::Remove:

            for (const svc::SettingId id : removed_with(edit)) {
                const auto text = svc::ini_value_text(id, svc::setting_built_in(id));
                if (!text)
                    return false;
                entries.push_back(Entry{.id = id, .text = *text});
                asked.push_back(
                    svc::IniEdit{.id = id, .scope = edit.scope, .edit = svc::SettingEdit::remove()}
                );
            }
            break;
        case Kind::AddEntry:
        case Kind::RemoveEntry:
        case Kind::kCount:
            return false;
    }
    kind_ = VideoOverlay::Trial;
    entries_ = std::move(entries);
    asked_ = std::move(asked);
    backstop_ = backstop;
    analog_ = svc::SafeAnalogStep{};
    direct_video_off_ = false;
    return true;
}

void TrialOverlay::begin_rescue(svc::SafeAnalogStep analog, bool direct_video_off) {
    TASTY_SEAT_BODY(TrialOverlay);
    entries_.clear();
    asked_.clear();
    backstop_.reset();
    for (const svc::SafeAssignment& a : svc::kSafePicture)
        entries_.push_back(entry_of(a.id, a.text));
    if (!analog.none()) {
        const svc::SafeAnalogSet& set = analog.analog_set();
        entries_.push_back(entry_of(svc::SettingId::ForcedScandoubler, set.forced_scandoubler));
        entries_.push_back(entry_of(svc::SettingId::CompositeSync, set.composite_sync));
    }
    if (direct_video_off)
        entries_.push_back(entry_of(svc::SettingId::DirectVideo, kOff));
    kind_ = VideoOverlay::Rescue;
    analog_ = analog;
    direct_video_off_ = direct_video_off;
}

void TrialOverlay::drop() noexcept {
    TASTY_SEAT_BODY(TrialOverlay);
    kind_ = VideoOverlay::None;
    entries_.clear();
    asked_.clear();
    backstop_.reset();
    analog_ = svc::SafeAnalogStep{};
    direct_video_off_ = false;
}

std::string TrialOverlay::text() const {
    TASTY_SEAT_BODY(TrialOverlay);
    if (!active())
        return {};
    std::string out{kGlobalHeader};
    for (const Entry& e : entries_) {
        out += svc::option_of(e.id).name;
        out += kAssign;
        out += e.text.view();
        out += kLineEnd;
    }
    return out;
}

}
