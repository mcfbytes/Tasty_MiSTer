// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/options_model.h"
#include "ui/options_surface.h"
#include "ui/saved_baseline.h"

namespace mister::ui {

struct PageContext;

class HdCoreSaveSurface final : public IOptionsSurface {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Target : std::uint8_t { Config, Dips };

    HdCoreSaveSurface(PageContext& ctx, Target target, std::string_view heading) noexcept;
    HdCoreSaveSurface(const HdCoreSaveSurface&) = delete;
    HdCoreSaveSurface& operator=(const HdCoreSaveSurface&) = delete;

    void refuse() override;
    proto::FieldValue field(proto::BitField bits) const override;
    void write_status(proto::BitField bits, proto::FieldValue value) override;
    void toggle(proto::BitField bits, bool ex) override;
    Transition open_browser(const OptionItem& row) override;
    PageId core_page(CorePage which) const override;
    const OptionsModel& model() const override;
    std::string_view heading() const override;
    StatusView live_words() const override;
    Transition open_recents(const OptionItem& row) override;
    void save_config() override;

    [[nodiscard]] const SavedBaseline& baseline() const noexcept { return baseline_; }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

    [[nodiscard]] infra::Tally saves() const noexcept { return saves_; }

private:
    PageContext& ctx_;
    Target target_;
    std::string_view heading_;
    OptionsModel model_{};
    SavedBaseline baseline_{};
    infra::Tally refusals_{};
    infra::Tally saves_{};
};

}
