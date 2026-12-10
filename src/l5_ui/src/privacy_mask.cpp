// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/privacy_mask.h"

#include <algorithm>
#include <optional>

#include "infra/opt_ref.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_value.h"
#include "ui/confirm_launch.h"
#include "ui/page_context.h"
#include "ui/settings/setting_format.h"

namespace mister::ui {
namespace {

constexpr svc::SettingNumber kPrivacyOff{0};

}

std::string PrivacyMask::shown(PrivateKind kind, std::string_view text, bool revealed) const {
    if (masks(kind) && !revealed)
        return masked_text(text);
    return std::string(text);
}

PrivacyMask privacy_mask_of(const PageContext& ctx) {
    const SettingAccess access{ctx.settings, ctx.clock, infra::OptRef<ConfirmLaunch>{}};
    if (!access.port())
        return PrivacyMask::of(true);
    const std::optional<svc::SettingNumber> held = access.current(svc::SettingId::HdStreamPrivacy)
                                                       .as_number();
    return PrivacyMask::of(!held || *held != kPrivacyOff);
}

std::string masked_text(std::string_view text) {
    constexpr char kMask = '*';
    constexpr std::string_view kKept = ":-. ";
    std::string out(text);
    std::ranges::replace_if(
        out,
        [&](char c) { return kKept.find(c) == std::string_view::npos; },
        kMask
    );
    return out;
}

}
