// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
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

    [[nodiscard]] bool shown(const PageView& at) const noexcept;
    [[nodiscard]] std::string classic_text(Row r, const PageView& at) const;
    [[nodiscard]] bool stippled(Row r, const PageView& at) const;
    [[nodiscard]] std::string_view hd_label(Row r) const noexcept;
    [[nodiscard]] std::string_view hd_value(Row r, const PageView& at) const noexcept;

    [[nodiscard]] Transition select(Row r, PageCall& at);

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    void step(Row r, CycleDir dir, OsdTree tree, PageCall& at);

    [[nodiscard]] static constexpr bool hd_steps(Row) noexcept { return true; }

    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    [[nodiscard]] bool enabled_(const PageView& at) const noexcept;
    infra::Tally refusals_{};
    AskId browsing_{};
};

}
