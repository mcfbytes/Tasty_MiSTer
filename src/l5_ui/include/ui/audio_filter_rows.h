// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/osd_tree.h"
#include "ui/types.h"

namespace mister::app {
class AudioPump;
}

namespace mister::ui {

struct BrowserLaunch;
struct PageContext;

[[nodiscard]] std::string_view filter_file_base(std::string_view name) noexcept;

[[nodiscard]] std::string filter_file_row(std::string_view name);

[[nodiscard]] std::string_view filter_file_value(std::string_view name) noexcept;

class AudioFilterRows final : public IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Row : std::uint8_t { Enable, File };

    AudioFilterRows() = default;
    AudioFilterRows(const AudioFilterRows&) = delete;
    AudioFilterRows& operator=(const AudioFilterRows&) = delete;

    void bind(PageContext& ctx) noexcept;

    [[nodiscard]] bool shown() const noexcept;
    [[nodiscard]] std::string classic_text(Row r) const;
    [[nodiscard]] bool stippled(Row r) const;
    [[nodiscard]] std::string_view hd_label(Row r) const noexcept;
    [[nodiscard]] std::string_view hd_value(Row r) const noexcept;

    [[nodiscard]] Transition select(Row r);

    void step(Row r, CycleDir dir, OsdTree tree);

    [[nodiscard]] static constexpr bool hd_steps(Row) noexcept { return true; }

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    [[nodiscard]] bool enabled_() const noexcept;

    infra::OptRef<app::AudioPump> audio_{};
    infra::OptRef<BrowserLaunch> browser_{};
    infra::Tally refusals_{};
};

}
