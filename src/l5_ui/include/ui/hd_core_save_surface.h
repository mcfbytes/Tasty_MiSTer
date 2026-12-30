// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/options_model.h"
#include "ui/options_surface.h"

namespace mister::ui {

class HdCoreSaveSurface final : public IOptionsSurface {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Target : std::uint8_t { Config, Dips };

    HdCoreSaveSurface(Target target, std::string_view heading) noexcept;
    HdCoreSaveSurface(const HdCoreSaveSurface&) = delete;
    HdCoreSaveSurface& operator=(const HdCoreSaveSurface&) = delete;

    void refuse() override;
    proto::FieldValue field(proto::BitField bits, const PageView& at) const override;
    void write_status(proto::BitField bits, proto::FieldValue value, PageCall& at) override;
    void toggle(proto::BitField bits, bool ex, PageCall& at) override;
    Transition open_browser(const OptionItem& row, PageCall& at) override;
    PageId core_page(CorePage which) const override;
    const OptionsModel& model() const override;
    std::string_view heading() const override;

    bool unsaved(const PageView& at) const override;
    Transition open_recents(const OptionItem& row, PageCall& at) override;
    void save_config(PageCall& at) override;

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    Target target_;
    std::string_view heading_;
    OptionsModel model_{};
    infra::Tally refusals_{};
};

}
