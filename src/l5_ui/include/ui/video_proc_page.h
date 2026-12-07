// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/audio_filter_rows.h"
#include "ui/browser_host.h"
#include "ui/osd_renderer.h"
#include "ui/osd_tree.h"
#include "ui/page.h"
#include "ui/types.h"

namespace mister::app {
class VideoFilterDesk;
}

namespace mister::ui {

struct BrowserLaunch;

class VideoProcPage final : public Page, public IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Item : std::uint8_t {
        Preset,
        HorzMode,
        HorzFile,
        VertMode,
        VertFile,
        ScanMode,
        ScanFile,
        IntlMode,
        IntlFile,
        Gamma,
        GammaFile,
        Mask,
        MaskFile,
        Reset,
        Back,
        AudioEnable,
        AudioFile,
        kCount
    };

    static constexpr RowCount kClassicLines{23};

    explicit VideoProcPage(OsdTree tree) noexcept : tree_(tree) {}

    VideoProcPage(const VideoProcPage&) = delete;
    VideoProcPage& operator=(const VideoProcPage&) = delete;

    PageId id() const override {
        TASTY_SEAT_BODY(VideoProcPage);
        return PageId::VideoProc;
    }

    void on_enter(PageContext& ctx) override;

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

    MenuMask mask() const override;
    void set_selection(RowIndex i) override;
    RowIndex selection() const override;

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;

    infra::Tally refusals() const noexcept override;

    [[nodiscard]] std::string line_text(RowIndex line) const;
    [[nodiscard]] bool line_stippled(RowIndex line) const;

    [[nodiscard]] RowIndex first_row() const noexcept { return first_row_; }

    [[nodiscard]] RowCount item_count() const;
    [[nodiscard]] app::hd::PageDescription::Row hd_row(RowIndex at) const;

    [[nodiscard]] std::optional<RowIndex> ordinal_of(Item item) const;
    [[nodiscard]] Item selected_item() const;

private:
    struct Order {
        std::array<Item, infra::ordinal(Item::kCount)> items{};
        RowCount count{};

        [[nodiscard]] RowSpan<const Item> view() const noexcept {
            return RowSpan<const Item>{std::span<const Item>{items.data(), count.size()}};
        }
    };

    [[nodiscard]] Order order_() const;
    [[nodiscard]] infra::OptRef<app::VideoFilterDesk> desk_() const noexcept;

    [[nodiscard]] bool horz_on_() const noexcept;
    [[nodiscard]] bool gamma_on_() const noexcept;
    [[nodiscard]] bool mask_on_() const noexcept;
    [[nodiscard]] std::string item_text_(Item item) const;
    [[nodiscard]] bool item_stippled_(Item item) const;
    [[nodiscard]] std::string_view item_value_(Item item) const;
    [[nodiscard]] Transition select_(Item item);

    void toggle_(Item item);
    void step_(Item item, CycleDir dir);
    [[nodiscard]] Transition open_picker_(Item item);
    void track_viewport_() noexcept;

    [[nodiscard]] std::optional<Glyph> leftchar_of_(proto::OsdRow row) const noexcept;

    OsdTree tree_;
    infra::OptRef<app::VideoFilterDesk> desk_ref_{};
    infra::OptRef<BrowserLaunch> browser_{};
    AudioFilterRows audio_{};
    Item sel_ = Item::Preset;

    Item picking_ = Item::Preset;
    RowIndex first_row_{};
    infra::Tally refusals_{};
};

}
